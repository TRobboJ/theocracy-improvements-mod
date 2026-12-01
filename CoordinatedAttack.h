#ifndef THEOCRACY_COORDINATED_ATTACK_H
#define THEOCRACY_COORDINATED_ATTACK_H

/* The coordinator runs only on native unit ticks. It owns no game objects
   and uses the stock order setters, range tests, and route finder. */
enum { ATTACK_GROUPS = 16, ATTACK_MEMBERS = 121, ATTACK_FACTIONS = 11 };
typedef unsigned char (__thiscall *AttackPredicate)(const void *);
typedef unsigned char (__thiscall *AttackRangeTest)(const void *, const void *);
typedef void (__thiscall *AttackOrder)(void *, const void *, int, int);
typedef void (__thiscall *AttackPayload)(void *, const void *, int);
typedef const void *(__thiscall *AttackFaction)(const void *, unsigned);
typedef int (__thiscall *AttackHostility)(const void *, unsigned);

typedef struct {
    unsigned short id;
    unsigned char *unit;
    GamePoint offset;
    BOOL fresh;
} MarchMember;

typedef struct {
    unsigned count;
    unsigned char faction;
    unsigned char attack_flag;
    unsigned short target_id;
    const unsigned char *target;
    GamePoint objective;
    MarchMember members[ATTACK_MEMBERS];
} MarchGroup;

static MarchGroup march_groups[ATTACK_GROUPS];
static unsigned char march_membership[65536];
static void *march_province;
static const void *march_session;
static BOOL march_installed;

static unsigned short attack_unit_id(const unsigned char *unit) {
    unsigned short id;
    memcpy(&id, unit + 0x94, sizeof id);
    return id;
}

static unsigned attack_dword(const unsigned char *field) {
    unsigned value;
    memcpy(&value, field, sizeof value);
    return value;
}

static GamePoint attack_unit_point(const unsigned char *unit) {
    short tile[2];
    memcpy(tile, unit + 0xe3, sizeof tile);
    return (GamePoint){tile[0], tile[1]};
}

static BOOL attack_live(const unsigned char *unit) {
    return unit && ((AttackPredicate)0x00407760)(unit) &&
        !((GovernorPointer)0x004692e0)((void *)(unit + 0xe1));
}

static BOOL attack_can_fight(const unsigned char *unit) {
    const unsigned *table = *(const unsigned **)unit;
    return ((AttackPredicate)table[0x48 / 4])(unit) ||
           ((AttackPredicate)table[0x4c / 4])(unit);
}

static void clear_march_group(unsigned index) {
    MarchGroup *group = &march_groups[index];
    for (unsigned i = 0; i < group->count; ++i) {
        unsigned short id = group->members[i].id;
        if (march_membership[id] == index + 1)
            march_membership[id] = 0;
    }
    group->count = 0;
}

static void update_march_context(void) {
    void *province = *(void **)0x006a42a8;
    const void *session = *(const void **)0x00610664;
    if (province != march_province || session != march_session) {
        memset(march_groups, 0, sizeof march_groups);
        memset(march_membership, 0, sizeof march_membership);
        march_province = province;
        march_session = session;
    }
}

static unsigned attack_tile_distance(GamePoint a, GamePoint b) {
    return max(labs(a.x - b.x), labs(a.y - b.y) / 2);
}

static BOOL attack_in_range(const unsigned char *unit, const unsigned char *enemy,
                            unsigned distance) {
    const unsigned *table = *(const unsigned **)unit;
    if (((AttackPredicate)table[0x48 / 4])(unit) && distance <= 2 &&
        ((AttackRangeTest)0x0049ae40)(unit, enemy))
        return TRUE;
    if (!((AttackPredicate)table[0x4c / 4])(unit))
        return FALSE;
    unsigned range = ((AttackPredicate)table[0x30 / 4])(unit);
    return distance <= range && ((AttackRangeTest)0x0049af70)(unit, enemy);
}

static BOOL attack_hostile(unsigned faction, unsigned other) {
    const void *relations = ((AttackFaction)0x004acff0)(march_session, other);
    return relations && ((AttackHostility)0x00431660)(relations, faction);
}

static void consider_attack_target(const unsigned char *unit, const unsigned char *candidate,
                                   GamePoint position, const unsigned char **best,
                                   unsigned *best_distance) {
    unsigned distance = attack_tile_distance(position, attack_unit_point(candidate));
    if (distance >= *best_distance || !attack_live(candidate) ||
        !attack_in_range(unit, candidate, distance))
        return;
    *best = candidate;
    *best_distance = distance;
}

static const unsigned char *closest_march_enemy(const unsigned char *unit, unsigned faction,
                                                GamePoint position, const unsigned char *objective) {
    GovernorPointer first = (GovernorPointer)0x00418eb0;
    GovernorPointer next = (GovernorPointer)0x00418eb0;
    GovernorPointer first_member = (GovernorPointer)0x00429710;
    GovernorPointer next_member = (GovernorPointer)0x004186f0;
    const unsigned char *best = NULL;
    unsigned distance = UINT_MAX;
    if (objective) {
        consider_attack_target(unit, objective, position, &best, &distance);
        if (best)
            return best;
    }
    for (unsigned other = 0; other < ATTACK_FACTIONS; ++other) {
        if (other == faction || !attack_hostile(faction, other))
            continue;
        unsigned char *roster = (unsigned char *)march_province + 0x40b7f + other * 0x30;
        for (unsigned char *head = first(roster); head; head = next(head)) {
            consider_attack_target(unit, head, position, &best, &distance);
            for (unsigned char *child = first_member(head); child; child = next_member(child))
                consider_attack_target(unit, child, position, &best, &distance);
        }
        for (unsigned char *solo = first(roster + 0x18); solo; solo = next(solo))
            consider_attack_target(unit, solo, position, &best, &distance);
    }
    return best;
}

static void prepare_coordinated_advance(unsigned char *, const GamePoint *);

static GamePoint march_destination(const MarchGroup *group, const MarchMember *member) {
    return (GamePoint){max(0, group->objective.x + member->offset.x),
                       max(0, group->objective.y + member->offset.y)};
}

static void __thiscall dispatch_march_attack(unsigned char *leader, const unsigned char *target,
                                             int attack_flag, int formation_flag) {
    AttackOrder stock = (AttackOrder)0x004a1ab0;
    update_march_context();
    GovernorPointer first = (GovernorPointer)0x00429710;
    GovernorPointer next = (GovernorPointer)0x004186f0;
    unsigned char *child = first(leader);
    if (!march_province || !march_session || !child || !target || !(formation_flag & 255) ||
        ((AttackPredicate)0x00407890)(march_session) ||
        leader[0xae] != ((AttackPredicate)0x004348b0)(march_session) ||
        !attack_live(leader) || !attack_live(target) || target[0xae] >= ATTACK_FACTIONS ||
        !attack_hostile(leader[0xae], target[0xae])) {
        stock(leader, target, attack_flag, formation_flag);
        return;
    }
    unsigned short leader_id = attack_unit_id(leader);
    if (march_membership[leader_id])
        clear_march_group(march_membership[leader_id] - 1);
    unsigned index = 0;
    while (index < ATTACK_GROUPS && march_groups[index].count)
        ++index;
    if (index == ATTACK_GROUPS) {
        stock(leader, target, attack_flag, formation_flag);
        return;
    }
    MarchGroup *group = &march_groups[index];
    group->faction = leader[0xae];
    group->attack_flag = (unsigned char)attack_flag;
    group->target = target;
    group->target_id = attack_unit_id(target);
    group->objective = attack_unit_point(target);
    GamePoint origin = attack_unit_point(leader);
    group->members[0] = (MarchMember){leader_id, leader, {0, 0}, TRUE};
    group->count = 1;
    march_membership[leader_id] = index + 1;
    ((GameMethod)0x004a3070)(leader + 0x96);
    for (; child && group->count < ATTACK_MEMBERS; child = next(child)) {
        unsigned short id = attack_unit_id(child);
        if (!attack_live(child) || child[0xae] != group->faction)
            continue;
        if (march_membership[id])
            clear_march_group(march_membership[id] - 1);
        GamePoint location = attack_unit_point(child);
        group->members[group->count++] = (MarchMember){id, child,
            {location.x - origin.x, location.y - origin.y}, TRUE};
        march_membership[id] = index + 1;
        ((GameMethod)0x004a3070)(child + 0x96);
    }
    for (unsigned i = 0; i < group->count; ++i) {
        MarchMember *member = &group->members[i];
        GamePoint destination = march_destination(group, member);
        prepare_coordinated_advance(member->unit, &destination);
    }
}

static void __thiscall update_march_order(unsigned char *unit) {
    GameMethod stock = (GameMethod)0x004a1e10;
    update_march_context();
    unsigned short id = attack_unit_id(unit);
    unsigned selected = march_membership[id];
    if (selected) {
        MarchGroup *group = &march_groups[selected - 1];
        MarchMember *member = group->members;
        while (member != group->members + group->count && member->id != id)
            ++member;
        unsigned char *leader = group->members[0].unit;
        const unsigned char *const *registry = (void *)0x006181d8;
        if (member == group->members + group->count || member->unit != unit ||
            registry[group->members[0].id] != leader || !attack_live(leader) ||
            attack_dword(unit + 0x96)) {
            clear_march_group(selected - 1);
        } else if (!attack_live(unit) || unit[0xae] != group->faction ||
            (unit != leader && ((GovernorPointer)0x00407840)(unit) != leader)) {
            march_membership[id] = 0;
        } else {
            const unsigned char *target = group->target;
            if (target && (registry[group->target_id] != target || !attack_live(target) ||
                target[0xae] >= ATTACK_FACTIONS || !attack_hostile(group->faction, target[0xae]))) {
                group->target = target = NULL;
            }
            if (target)
                group->objective = attack_unit_point(target);
            GamePoint position = attack_unit_point(unit);
            const unsigned char *enemy = NULL, *current = NULL;
            if (attack_can_fight(unit)) {
                if (!member->fresh && attack_dword(unit + 0xfa) == 4)
                    current = ((GovernorPointer)0x00401c40)(unit + 0x105);
                if (current && current[0xae] < ATTACK_FACTIONS && attack_live(current) &&
                    attack_hostile(group->faction, current[0xae]) &&
                    attack_in_range(unit, current, attack_tile_distance(position, attack_unit_point(current))))
                    enemy = current;
                else
                    enemy = closest_march_enemy(unit, group->faction, position, target);
            }
            if (enemy && enemy != current) {
                ((AttackPayload)0x004a4530)(unit + 0x96, enemy, group->attack_flag);
            } else if (!enemy) {
                GamePoint destination = march_destination(group, member);
                GamePoint previous;
                memcpy(&previous, unit + 0x15d, sizeof previous);
                unsigned state = attack_dword(unit + 0xfa);
                if (member->fresh || state == 4 || ((position.x != destination.x || position.y != destination.y) &&
                    (state != 0 || attack_tile_distance(previous, destination) > 1)))
                    ((AttackPayload)0x004a4440)(unit + 0x96, &destination, 0);
            }
            member->fresh = FALSE;
        }
    }
    stock(unit);
}

static void __thiscall regroup_march_order(unsigned char *leader) {
    update_march_context();
    unsigned selected = march_membership[attack_unit_id(leader)];
    if (selected) {
        MarchGroup *group = &march_groups[selected - 1];
        const unsigned char *const *registry = (void *)0x006181d8;
        for (unsigned i = 1; i < group->count; ++i) {
            MarchMember *member = &group->members[i];
            if (registry[member->id] == member->unit && attack_live(member->unit) &&
                ((GovernorPointer)0x00407840)(member->unit) == leader)
                ((GameMethod)0x004a1a80)(member->unit);
        }
        clear_march_group(selected - 1);
    }
    ((GameMethod)0x004a0c90)(leader);
}

static void install_coordinated_attack(void) {
    WCHAR path[MAX_PATH];
    if (!march_installed && get_mod_path(path, L"Options.ini") &&
        GetPrivateProfileIntW(L"Options", L"CoordinatedAttack", 1, path) == 1 &&
        realm_redirect(0x0049dab0, 0x004a1e10, update_march_order))
        march_installed = realm_redirect(0x004c9dad, 0x004a1ab0, dispatch_march_attack);
    if (march_installed) {
        static const unsigned regroup_calls[] = {
            0x004cb25d, 0x004d910e, 0x004d92c1, 0x004d9334, 0x004d9395,
        };
        for (unsigned i = 0; i < sizeof regroup_calls / sizeof regroup_calls[0]; ++i)
            realm_redirect(regroup_calls[i], 0x004a0c90, regroup_march_order);
    }
}

#endif
