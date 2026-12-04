/* A native ground command can give every selected unit a different tile. */
enum { MOVE_BATCHES = 16, MOVE_BATCH_MEMBERS = 256, MOVE_IDLE_GRACE = 120 };

typedef struct {
    unsigned char *unit;
    GamePoint destination;
    GamePoint last_tile;
    unsigned short id;
    unsigned idle_ticks;
    BOOL arrived;
} MoveBatchMember;

typedef struct {
    MoveBatchMember members[MOVE_BATCH_MEMBERS];
    unsigned count;
    BOOL overflow;
} MoveBatch;

static MoveBatch move_batches[MOVE_BATCHES];
static MoveBatchMember *move_batch_member[65536];
static MoveBatch *collecting_move_batch;
static const void *move_batch_province;
static const void *move_batch_session;

static void reset_move_batches_if_context_changed(void) {
    const void *province = *(const void **)0x006a42a8;
    const void *session = *(const void **)0x00610664;
    if (province == move_batch_province && session == move_batch_session) return;
    memset(move_batches, 0, sizeof move_batches);
    memset(move_batch_member, 0, sizeof move_batch_member);
    move_batch_province = province;
    move_batch_session = session;
}

static BOOL same_move_tile(GamePoint a, GamePoint b) {
    return a.x == b.x && a.y == b.y;
}

static void forget_move_member(MoveBatchMember *member) {
    if (move_batch_member[member->id] == member)
        move_batch_member[member->id] = NULL;
    member->unit = NULL;
}

static void capture_move_member(unsigned char *unit, const GamePoint *target) {
    if (!collecting_move_batch || !attack_live(unit)) return;
    unsigned short id = attack_unit_id(unit);
    if (move_batch_member[id]) forget_move_member(move_batch_member[id]);
    MoveBatch *batch = collecting_move_batch;
    if (batch->count == MOVE_BATCH_MEMBERS) {
        batch->overflow = TRUE;
        return;
    }
    MoveBatchMember *member = &batch->members[batch->count++];
    *member = (MoveBatchMember){unit, *target, attack_unit_point(unit), id, 0, FALSE};
    move_batch_member[id] = member;
}

static void clear_move_batch(MoveBatch *batch) {
    for (unsigned i = 0; i < batch->count; ++i)
        forget_move_member(&batch->members[i]);
    batch->count = 0;
    batch->overflow = FALSE;
}

static unsigned char __thiscall capture_group_move(void *selection, unsigned owner, LONG x, LONG y,
                                                   unsigned travel, unsigned formation) {
    typedef unsigned char (__thiscall *Dispatch)(void *, unsigned, LONG, LONG, unsigned, unsigned);
    void *session = *(void **)0x00610664;
    reset_move_batches_if_context_changed();
    MoveBatch *batch = NULL;
    if (session && move_batch_province && !((AttackPredicate)0x00407890)(session) &&
        (unsigned char)owner == ((AttackPredicate)0x004348b0)(session)) {
        for (unsigned i = 0; i < MOVE_BATCHES; ++i) {
            if (!move_batches[i].count) {
                batch = &move_batches[i];
                break;
            }
        }
    }
    collecting_move_batch = batch;
    unsigned char result = ((Dispatch)0x004c9910)(selection, owner, x, y, travel, formation);
    collecting_move_batch = NULL;
    if (batch && (!result || batch->overflow || batch->count < 2)) clear_move_batch(batch);
    return result;
}

static BOOL move_pending_matches(const MoveBatchMember *member, unsigned pending) {
    if (!pending) return TRUE;
    if (pending != 1 || member->arrived) return FALSE;
    short tile[2];
    memcpy(tile, member->unit + 0x9e, sizeof tile);
    return tile[0] == member->destination.x && tile[1] == member->destination.y;
}

/* The same native idle transition runs on arrival and after a blocked
   route. Arrival is established by the assigned tile, not by idle alone. */
static void __thiscall finish_batch_move(unsigned char *unit, unsigned idle_flags) {
    MoveBatchMember *member = move_batch_member[attack_unit_id(unit)];
    if (member && member->unit == unit && !attack_dword(unit + 0x96) &&
        same_move_tile(attack_unit_point(unit), member->destination))
        member->arrived = TRUE;
    ((void (__thiscall *)(void *, unsigned))0x0049cc70)(unit, idle_flags);
}

/* Reuse the game's Hold Position search radius without writing a
   persistent stance or changing which targets the unit can attack. */
static unsigned __thiscall batch_hold_range(unsigned char *unit) {
    typedef unsigned (__thiscall *Range)(const void *);
    Range stock = (Range)0x004a0620;
    const MoveBatchMember *member = move_batch_member[attack_unit_id(unit)];
    if (!member || member->unit != unit || !member->arrived || attack_dword(unit + 0x96) ||
        move_batch_province != *(const void **)0x006a42a8 ||
        move_batch_session != *(const void **)0x00610664 || unit[0x167])
        return stock(unit);
    unit[0x167] = 1;
    unsigned range = stock(unit);
    unit[0x167] = 0;
    return range;
}

static void update_move_batches(void) {
    reset_move_batches_if_context_changed();
    unsigned char *const *registry = (void *)0x006181d8;
    for (unsigned b = 0; b < MOVE_BATCHES; ++b) {
        MoveBatch *batch = &move_batches[b];
        BOOL waiting = FALSE;
        for (unsigned i = 0; i < batch->count; ++i) {
            MoveBatchMember *member = &batch->members[i];
            unsigned char *unit = member->unit;
            if (!unit) continue;
            if (registry[member->id] != unit || !attack_live(unit)) {
                forget_move_member(member);
                continue;
            }
            unsigned pending = attack_dword(unit + 0x96);
            if (!move_pending_matches(member, pending)) {
                forget_move_member(member);
                continue;
            }
            if (member->arrived) continue;
            GamePoint tile = attack_unit_point(unit);
            BOOL moving = attack_dword(unit + 0xfa) == 0;
            if (!pending && !moving &&
                same_move_tile(tile, member->destination)) {
                member->arrived = TRUE;
                continue;
            }
            if (moving && !same_move_tile(tile, member->last_tile)) {
                member->idle_ticks = 0;
            } else if (++member->idle_ticks >= MOVE_IDLE_GRACE) {
                // Keep native route retries, with a limit for units that stall.
                forget_move_member(member);
                continue;
            }
            member->last_tile = tile;
            waiting = TRUE;
        }
        if (!waiting) clear_move_batch(batch);
    }
}

static void install_group_move_hold(void) {
    realm_redirect(0x0049dd00, 0x0049cc70, finish_batch_move);
    realm_redirect(0x0049dd16, 0x0049cc70, finish_batch_move);
    static const unsigned range_calls[] = {0x0049f40a, 0x0049f456, 0x0049f48a, 0x004a07ad};
    for (unsigned i = 0; i < sizeof range_calls / sizeof *range_calls; ++i)
        realm_redirect(range_calls[i], 0x004a0620, batch_hold_range);
    realm_redirect(0x004d8a84, 0x004c9910, capture_group_move);
}
