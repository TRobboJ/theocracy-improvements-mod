#ifndef THEOCRACY_PROPHECY_VICTORY_H
#define THEOCRACY_PROPHECY_VICTORY_H

enum { VICTORY_CONTINUE = 0xa6a, VICTORY_EXIT = 0xa6b };
static unsigned prophecy_victory_choice;
static unsigned char *continued_prophecy_realm;

static void __thiscall choose_prophecy_ending(void *panel, void *const *notification) {
    unsigned short button_id;
    memcpy(&button_id, (unsigned char *)*notification + 0x38, sizeof button_id);
    if (button_id == VICTORY_CONTINUE || button_id == VICTORY_EXIT)
        prophecy_victory_choice = button_id;
    else
        ((SetPointer)0x004730c0)(panel, notification);
}

static unsigned show_realm_ending_prompt(const char *message) {
    typedef void *(__thiscall *ConstructConfirmation)(void *, const char *, int, int, void *);
    typedef void (__thiscall *AttachConfirmation)(void *, void *, int);
    typedef void *(__thiscall *PopDisplayEvent)(void *, void *);
    typedef void (__thiscall *DeleteControl)(void *, int);
    typedef void (__cdecl *DeleteEvent)(void *);
    unsigned char *engine = *(void **)0x006c030c;
    void *mode = NULL;
    if (engine)
        memcpy(&mode, engine + 0x22, sizeof mode);
    if (!realm_stock_prophecy() || !mode || mode != *(void **)0x00612d84) return 0;

    unsigned char storage[0x2ad] __attribute__((aligned(4)));
    unsigned char *panel = ((ConstructConfirmation)0x00472ea0)(
        storage, message, 0, 0, NULL);
    const unsigned *stock_table = *(const unsigned **)panel;
    unsigned table[6];
    memcpy(table, stock_table, sizeof table);
    table[3] = (unsigned)choose_prophecy_ending;
    *(unsigned **)panel = table;
    ((SetPointer)0x00456c20)(panel + 0x6c, "Continue");
    ((SetPointer)0x00456c20)(panel + 0x14c, "Exit");
    prophecy_victory_choice = 0;
    ((AttachConfirmation)0x00471fb0)(engine, panel, 1);
    while (!prophecy_victory_choice && !*(volatile unsigned char *)(panel + 0x48)) {
        ((GameMethod)0x0054f3b0)(mode);
        void *event[2];
        while (((PopDisplayEvent)0x0044db20)(mode, event), event[0]) {
            unsigned short id;
            memcpy(&id, (unsigned char *)event[0] + 0x38, sizeof id);
            if (id == VICTORY_CONTINUE || id == VICTORY_EXIT)
                prophecy_victory_choice = id;
            else if (id == 0xffff)
                ((DeleteEvent)0x0056cdd0)(event[1]);
        }
        ((GameMethod)0x0054f3e0)(mode);
        Sleep(1);
    }
    *(const unsigned **)panel = stock_table;
    ((DeleteControl)stock_table[0])(panel, 0);
    return prophecy_victory_choice;
}

static void __cdecl show_prophecy_ending_choice(void) {
    if (show_realm_ending_prompt("You have defeated the Spanish.") == VICTORY_CONTINUE)
        continued_prophecy_realm = *(void **)0x006115e8;
    else
        ((void (__cdecl *)(void))0x00494900)();
}

#ifdef THEOCRACY_CAMPAIGN_PREVIEW
static BOOL scheduled_spanish_victory_pending(const unsigned char *realm) {
    if (!campaign_active_invasion.landfall_count) return FALSE;
    const unsigned char *handler = *(const void *const *)(realm + 0x1f33f);
    const unsigned char *timers = handler ? *(const void *const *)(handler + 8) : NULL;
    const unsigned char *first = timers ? *(const void *const *)(timers + 8) : NULL;
    if (!first || !first[0x19]) return TRUE;
    unsigned count = ((unsigned (__thiscall *)(const void *))0x0056c260)(realm + 0x1f343);
    for (unsigned i = 0; i < count; ++i) {
        const void *unit = ((const void *(__thiscall *)(const void *, unsigned))0x005279b0)(realm + 0x1f343, i);
        if (unit && ((unsigned char (__thiscall *)(const void *))0x005256d0)(unit) == 6)
            return TRUE;
    }
    return FALSE;
}
#endif

static void __thiscall check_prophecy_outcome(unsigned char *realm) {
    unsigned count;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    unsigned threshold = 2 * *(const unsigned *)0x005d8190;
    memcpy(&count, realm + 0x7f4, sizeof count);
    if (count == threshold && scheduled_spanish_victory_pending(realm)) {
        // Keep other stock outcomes available while the Spanish victory condition is premature.
        unsigned waiting = threshold + 1;
        memcpy(realm + 0x7f4, &waiting, sizeof waiting);
        ((GameMethod)0x00519020)(realm);
        if (*(void **)0x006115e8 == realm) memcpy(realm + 0x7f4, &count, sizeof count);
    } else
#endif
    {
        ((GameMethod)0x00519020)(realm);
    }
    if (continued_prophecy_realm != realm) {
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
        check_campaign_victory(realm);
#endif
        return;
    }
    continued_prophecy_realm = NULL;
    if (*(void **)0x006115e8 != realm)
        return;

    /* Stock victory leaves the simulation gate closed. Advance the saved
       counter past its exact victory value so the restored gate can keep
       time running without replaying the ending after a save and load. */
    memcpy(&count, realm + 0x7f4, sizeof count);
    ++count;
    memcpy(realm + 0x7f4, &count, sizeof count);
    unsigned char *campaign;
    memcpy(&campaign, realm + 0x13c8, sizeof campaign);
    if (campaign)
        campaign[0x4de] = 1;
}

static void install_prophecy_victory(void) {
    static const unsigned outcome_calls[] = {0x004d32bf, 0x0051857b, 0x00519008};
    for (unsigned i = 0; i < sizeof outcome_calls / sizeof outcome_calls[0]; ++i)
        if (!realm_redirect(outcome_calls[i], 0x00519020, check_prophecy_outcome))
            return;
    realm_redirect(0x004b1cfb, 0x00494900, show_prophecy_ending_choice);
}

#endif
