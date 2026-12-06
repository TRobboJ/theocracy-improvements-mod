#ifndef THEOCRACY_CAMPAIGN_MISSIONS_H
#define THEOCRACY_CAMPAIGN_MISSIONS_H

static BOOL campaign_mission_hooks_ready;

static unsigned editable_campaign_missions(unsigned slots) {
    const unsigned pilot_missions = (1u << 1) | (1u << 8);
    return slots & (campaign_mission_hooks_ready ? PLAYER_FACING_MISSION_BITS : pilot_missions);
}

enum { CAMPAIGN_MISSION_TABLE = 0x00586fb0, CAMPAIGN_MISSION_TABLE_SIZE = 0x48 };

static unsigned campaign_mission_slot(const void *mission) {
    if (!mission)
        return 0;
    unsigned table = *(const unsigned *)mission;
    if (table < CAMPAIGN_MISSION_TABLE)
        return 0;
    unsigned offset = table - CAMPAIGN_MISSION_TABLE;
    unsigned slot = offset / CAMPAIGN_MISSION_TABLE_SIZE + 1;
    return slot <= 11 && offset % CAMPAIGN_MISSION_TABLE_SIZE == 0 ? slot : 0;
}

static BOOL campaign_mission_disabled(const void *mission) {
    return campaign_disabled_missions
        && (campaign_disabled_missions & (1u << campaign_mission_slot(mission)));
}

static BOOL campaign_mission_dormant(const void *mission) {
    // Keep the mission attached and serialized so published games can use it.
    return campaign_mission_disabled(mission)
        || (campaign_editing && campaign_mission_slot(mission) != 0);
}

enum { MISSION_CHECK, MISSION_BRIEF, MISSION_RESULT, MISSION_FAIL, MISSION_ENTER };
static const unsigned campaign_mission_operations[][5] = {
    {0x004b2920, 0x004b27e0, 0x004b2a90, 0x004b2b50, 0x004b2810},
    {0x004b3260, 0x004b3120, 0x004b33d0, 0x004b3650, 0x004b3150},
    {0x004b4150, 0x004b3fa0, 0x004b4320, 0x004b4640, 0x004b40a0},
    {0x004b4cd0, 0x004b4b00, 0x004b4e30, 0x00401750, 0x004b4ca0},
    {0x004b5620, 0x004b5480, 0x004b5800, 0x004b5b00, 0x004b5490},
    {0x004b6060, 0x004b5f20, 0x004b6280, 0x00401750, 0x004b5f50},
    {0x004b6d90, 0x004b6c70, 0x004b6f00, 0x004b6ff0, 0x004b6ca0},
    {0x004b75a0, 0x004b73c0, 0x004b76b0, 0x00401750, 0x004b73d0},
    {0x004b7e70, 0x004b7de0, 0x004b7eb0, 0x00401750, 0x004b7e10},
    {0x004b8270, 0x004b80f0, 0x004b8440, 0x00401750, 0x004b8230},
    {0x004b9070, 0x004b8cd0, 0x004b94b0, 0x004b9640, 0x004b8ce0},
};

static void __thiscall skip_campaign_mission_enter(void *mission, void *province) {
    (void)mission;
    (void)province;
}

static BOOL set_campaign_mission_entry_dormant(BOOL editing) {
    unsigned skip = (unsigned)skip_campaign_mission_enter;
    for (unsigned i = 0; i < ARRAYSIZE(campaign_mission_operations); ++i) {
        unsigned *slot = (void *)(CAMPAIGN_MISSION_TABLE + i * CAMPAIGN_MISSION_TABLE_SIZE + 0x0c);
        unsigned stock = campaign_mission_operations[i][MISSION_ENTER];
        unsigned expected = editing ? stock : skip;
        unsigned replacement = editing ? skip : stock;
        if (*slot == replacement)
            continue;
        if (*slot != expected || !realm_patch(slot, &replacement, sizeof replacement))
            return FALSE;
    }
    return TRUE;
}

static void campaign_mission_dispatch(void *mission, unsigned operation) {
    typedef void (__thiscall *Operation)(void *);
    unsigned slot = campaign_mission_slot(mission);
    if (slot && !campaign_mission_dormant(mission))
        ((Operation)campaign_mission_operations[slot - 1][operation])(mission);
}

static unsigned char __thiscall campaign_mission_check(void *mission) {
    typedef unsigned char (__thiscall *CheckOutcome)(void *);
    unsigned slot = campaign_mission_slot(mission);
    if (!slot || campaign_mission_dormant(mission)) return 0;
    return ((CheckOutcome)campaign_mission_operations[slot - 1][MISSION_CHECK])(mission);
}

static void __thiscall campaign_mission_brief(void *mission) {
    campaign_mission_dispatch(mission, MISSION_BRIEF);
}

static void __thiscall campaign_mission_result(void *mission) {
    campaign_mission_dispatch(mission, MISSION_RESULT);
}

static void __thiscall campaign_mission_fail(void *mission) {
    campaign_mission_dispatch(mission, MISSION_FAIL);
}

typedef unsigned char (__thiscall *CampaignMissionStatus)(const void *);

// The scheduler skips setup on true and skips activation on false.
static unsigned char __thiscall campaign_mission_skip_setup(const void *mission) {
    return campaign_mission_dormant(mission)
        || ((CampaignMissionStatus)0x004b9be0)(mission);
}

static unsigned char __thiscall campaign_mission_allow_briefing(const void *mission) {
    return !campaign_mission_dormant(mission)
        && ((CampaignMissionStatus)0x004b9be0)(mission);
}

static unsigned char __thiscall campaign_mission_skip_immediate(const void *mission) {
    return campaign_mission_dormant(mission)
        || ((CampaignMissionStatus)0x004348b0)(mission);
}

static void __thiscall campaign_mission_attach(void *list, void *mission) {
    typedef void (__thiscall *Attach)(void *, void *);
    if (!campaign_mission_disabled(mission))
        ((Attach)0x0043fa20)(list, mission);
}

static void __thiscall campaign_mission_schedule(void *timer, const void *date, int slot) {
    typedef void (__thiscall *Schedule)(void *, const void *, int);
    if (slot != 6 || !(campaign_disabled_missions & (1u << 6)))
        ((Schedule)0x00460f90)(timer, date, slot);
}

static unsigned char __thiscall campaign_mission_timer_fired(void *timer) {
    unsigned char *state = timer;
    // The first two Prophecy timers target slot 6. The Spanish timers use -1.
    if (campaign_editing && state[0x18] == 6)
        return 0;
    if ((campaign_disabled_missions & (1u << 6)) && state[0x18] == 6) {
        typedef void (__thiscall *ResetTimer)(void *);
        ((ResetTimer)0x00460f20)(timer);
    }
    return ((CampaignMissionStatus)0x004693e0)(timer);
}

static void install_campaign_mission_hooks(void) {
    if (campaign_mission_hooks_ready)
        return;
    static const struct {
        unsigned address, stock;
        const void *replacement;
    } hooks[] = {
        {0x004b0677, 0x004b9be0, campaign_mission_skip_setup},
        {0x004b06f0, 0x004b9be0, campaign_mission_allow_briefing},
        {0x004b07a3, 0x004b9be0, campaign_mission_skip_setup},
        {0x004b0816, 0x004b9be0, campaign_mission_allow_briefing},
        {0x004b0879, 0x004b9be0, campaign_mission_skip_setup},
        {0x004b0950, 0x004b9be0, campaign_mission_allow_briefing},
        {0x004b09ec, 0x004b9be0, campaign_mission_skip_setup},
        {0x004b0a5e, 0x004b9be0, campaign_mission_allow_briefing},
        {0x004b0ac1, 0x004348b0, campaign_mission_skip_immediate},
        {0x004b0bb7, 0x004b9be0, campaign_mission_skip_setup},
        {0x004b0c9e, 0x004b9be0, campaign_mission_allow_briefing},
        {0x004b0d8e, 0x004b9be0, campaign_mission_skip_setup},
        {0x004b0e00, 0x004b9be0, campaign_mission_allow_briefing},
        {0x004b0eaa, 0x004b9be0, campaign_mission_skip_setup},
        {0x004b0f9c, 0x004b9be0, campaign_mission_allow_briefing},
        {0x004b100f, 0x004b9be0, campaign_mission_skip_setup},
        {0x004b1082, 0x004b9be0, campaign_mission_allow_briefing},
        {0x004b1107, 0x004b9be0, campaign_mission_skip_setup},
        {0x004b11f9, 0x004b9be0, campaign_mission_allow_briefing},
        {0x004b0b51, 0x00460f90, campaign_mission_schedule},
        {0x004b0bac, 0x00460f90, campaign_mission_schedule},
        {0x004b0c25, 0x00460f90, campaign_mission_schedule},
        {0x004b0634, 0x004693e0, campaign_mission_timer_fired},
        {0x004b036d, 0x0043fa20, campaign_mission_attach},
        {0x004b047c, 0x0043fa20, campaign_mission_attach},
        {0x004b04c0, 0x0043fa20, campaign_mission_attach},
        {0x004b04ce, 0x0043fa20, campaign_mission_attach},
    };
    static const unsigned offsets[] = {0x10, 0x14, 0x24, 0x28};
    static const void *const wrappers[] = {campaign_mission_check, campaign_mission_brief,
        campaign_mission_result, campaign_mission_fail};
    enum { operations = ARRAYSIZE(offsets), entries = ARRAYSIZE(campaign_mission_operations) * operations };
    unsigned *words[entries];
    for (unsigned i = 0; i < entries; ++i) {
        words[i] = (void *)(CAMPAIGN_MISSION_TABLE + (i / operations) * CAMPAIGN_MISSION_TABLE_SIZE
            + offsets[i % operations]);
        if (*words[i] != campaign_mission_operations[i / operations][i % operations])
            return;
    }
    for (unsigned i = 0; i < ARRAYSIZE(hooks); ++i) {
        const unsigned char *opcode = (const void *)hooks[i].address;
        int displacement;
        memcpy(&displacement, opcode + 1, sizeof displacement);
        if (*opcode != 0xe8 || hooks[i].address + 5 + displacement != hooks[i].stock)
            return;
    }
    unsigned tables_patched = 0, calls_patched = 0;
    for (; tables_patched < entries; ++tables_patched) {
        if (!realm_patch(words[tables_patched], &wrappers[tables_patched % operations], sizeof(unsigned)))
            break;
    }
    if (tables_patched == entries) {
        for (; calls_patched < ARRAYSIZE(hooks); ++calls_patched) {
            if (!realm_redirect(hooks[calls_patched].address, hooks[calls_patched].stock,
                                hooks[calls_patched].replacement))
                break;
        }
        if (calls_patched == ARRAYSIZE(hooks)) {
            campaign_mission_hooks_ready = TRUE;
            return;
        }
    }
    while (calls_patched) {
        --calls_patched;
        realm_redirect(hooks[calls_patched].address, (unsigned)hooks[calls_patched].replacement,
                       (const void *)hooks[calls_patched].stock);
    }
    while (tables_patched) {
        --tables_patched;
        realm_patch(words[tables_patched],
            &campaign_mission_operations[tables_patched / operations][tables_patched % operations],
            sizeof(unsigned));
    }
}

#endif
