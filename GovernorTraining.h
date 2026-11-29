#ifndef THEOCRACY_GOVERNOR_TRAINING_H
#define THEOCRACY_GOVERNOR_TRAINING_H

typedef unsigned char (__thiscall *GovernorEligible)(void *, const void *, unsigned);
typedef unsigned short (__thiscall *GovernorCategory)(const void *);
typedef void *(__thiscall *GovernorPointer)(void *);
typedef unsigned (__thiscall *GovernorIndex)(void *);
typedef void (__thiscall *GovernorReleasePass)(void *);

static unsigned char governor_free_slaves[65536 / 8];
static void *governor_snapshot_handler;
static int governor_has_training_demand;

static unsigned governor_unit_id(const unsigned char *unit) {
    return unit[0x94] | ((unsigned)unit[0x95] << 8);
}

static int governor_is_operating_producer(unsigned char *building) {
    if (!building)
        return 0;
    const unsigned int *table = *(const unsigned int **)building;
    // This native getter is shared by farms, mines and other producers.
    return table[0x10 / 4] == 0x0041adc0 && !building[0xac] && !building[0xad]
        && ((GovernorIndex)0x0041adc0)(building) < 7;
}

__declspec(dllexport) unsigned char __cdecl TheocracyGovernorTraining(
    unsigned char *handler, unsigned char *unit, unsigned allow_existing
) {
    GovernorEligible eligible = (GovernorEligible)0x0048f9b0;
    GovernorPointer association = (GovernorPointer)0x00429750;
    if (unit) {
        if (allow_existing) {
            if (governor_has_training_demand && handler == governor_snapshot_handler) {
                const unsigned int *unit_table = *(const unsigned int **)unit;
                if (governor_is_operating_producer(association(unit)) ||
                    governor_is_operating_producer(((GovernorPointer)unit_table[0xe8 / 4])(unit)))
                    return 0;
            }
            return eligible(handler, unit, allow_existing);
        }
        unsigned id = governor_unit_id(unit);
        return handler == governor_snapshot_handler
            && (governor_free_slaves[id / 8] & (1u << (id % 8)))
            && !association(unit) && eligible(handler, unit, 0);
    }

    // Stock releases some workers before filling training slots. Training
    // must use the free pool as it stood before the release pass.
    governor_snapshot_handler = handler;
    governor_has_training_demand = 0;
    memset(governor_free_slaves, 0, sizeof governor_free_slaves);
    if (*(const unsigned char *)0x00616344) {
        unsigned char *province = *(unsigned char **)(handler + 0x18);
        unsigned owner = province[0x40a96];
        GovernorPointer first = (GovernorPointer)0x004186e0;
        GovernorPointer next = (GovernorPointer)0x004186f0;
        GovernorCategory category = (GovernorCategory)0x00403150;
        GovernorPointer first_building = (GovernorPointer)0x00418eb0;
        GovernorPointer next_building = (GovernorPointer)0x00418ec0;
        for (unsigned char *building = first_building(province + 0x40b1b); building;
             building = next_building(building)) {
            const unsigned int *table = *(const unsigned int **)building;
            if (table[0x34 / 4] != 0x0046e5a0 || table[0xd0 / 4] != 0x00413380 ||
                building[0xac] || building[0xad] ||
                (!building[0x21e] && !*(const unsigned int *)(building + 0x21a)))
                continue;
            unsigned role = ((GovernorIndex)table[0xd0 / 4])(building);
            if (role < 42 && *(const unsigned int *)(handler + 0x1d + role * 4)) {
                governor_has_training_demand = 1;
                break;
            }
        }
        void *roster = province + 0x40b7f + owner * 0x30;
        for (unsigned char *candidate = first(roster); candidate; candidate = next(candidate)) {
            if (category(candidate) != 25 || association(candidate) || !eligible(handler, candidate, 0))
                continue;
            unsigned id = governor_unit_id(candidate);
            governor_free_slaves[id / 8] |= 1u << (id % 8);
        }
    }
    ((GovernorReleasePass)0x0048fae0)(handler);
    return 0;
}

#endif
