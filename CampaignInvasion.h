#ifndef THEOCRACY_CAMPAIGN_INVASION_H
#define THEOCRACY_CAMPAIGN_INVASION_H

enum { CAMPAIGN_LANDFALL_LIMIT = 64, CAMPAIGN_LANDFALL_TEXT = 1100 };

typedef struct {
    unsigned year, month, day, province; // Province IDs are one-based internally.
} CampaignLandfall;

typedef struct {
    unsigned year, month, day; // Displayed calendar date. Year zero keeps stock scheduling.
    unsigned province;         // One-based coastal province ID. Zero chooses a coast at random.
    unsigned count;            // Number of distinct landfalls per wave.
    unsigned landfall_count;
    CampaignLandfall landfalls[CAMPAIGN_LANDFALL_LIMIT];
} CampaignInvasion;

/* Native Realm provinces touching the open-ocean mask in the shipped map. */
static const unsigned campaign_landing_coasts[] = {
    0, 1, 3, 5, 6, 7, 10, 12, 14, 15, 18, 19, 24, 25, 26, 27, 29, 30,
    32, 33, 34, 35, 39, 40, 41, 42, 43
};

static BOOL campaign_valid_coast(unsigned province) {
    for (unsigned i = 0; i < ARRAYSIZE(campaign_landing_coasts); ++i)
        if (province == campaign_landing_coasts[i] + 1) return TRUE;
    return FALSE;
}

static BOOL campaign_valid_date(unsigned year, unsigned month, unsigned day) {
    return year && year <= 9999 && month && month <= 18 && day && day <= 20;
}

static unsigned campaign_landfall_order(CampaignLandfall landfall) {
    return landfall.year * 10000 + landfall.month * 100 + landfall.day;
}

static BOOL valid_campaign_invasion(CampaignInvasion options) {
    if (options.landfall_count) {
        if (options.landfall_count > CAMPAIGN_LANDFALL_LIMIT || options.year || options.month
            || options.day || options.province || options.count) return FALSE;
        unsigned previous = 0;
        for (unsigned i = 0; i < options.landfall_count; ++i) {
            CampaignLandfall event = options.landfalls[i];
            unsigned order = campaign_landfall_order(event);
            if (!campaign_valid_date(event.year, event.month, event.day)
                || !campaign_valid_coast(event.province) || order < previous) return FALSE;
            previous = order;
        }
        return TRUE;
    }
    if (!options.year)
        return !options.month && !options.day && !options.province && !options.count;
    return campaign_valid_date(options.year, options.month, options.day) && options.count <= 3
        && (!options.province || (options.count && campaign_valid_coast(options.province)));
}

static inline BOOL format_campaign_landfalls(const CampaignInvasion *options, char *out, size_t capacity) {
    if (!capacity || !options->landfall_count || !valid_campaign_invasion(*options)) return FALSE;
    for (unsigned i = 0; i < options->landfall_count; ++i) {
        CampaignLandfall event = options->landfalls[i];
        int n = snprintf(out, capacity, "%s%u/%u/%u/%u", i ? ";" : "",
            event.year, event.month, event.day, event.province);
        if (n < 0 || (size_t)n >= capacity) return FALSE;
        out += n;
        capacity -= (size_t)n;
    }
    return TRUE;
}

static inline BOOL parse_campaign_landfalls(const char *text, CampaignInvasion *out) {
    CampaignInvasion options = {0};
    for (;;) {
        if (options.landfall_count == CAMPAIGN_LANDFALL_LIMIT || *text < '0' || *text > '9')
            return FALSE;
        CampaignLandfall *event = &options.landfalls[options.landfall_count++];
        int n = 0;
        if (sscanf(text, "%4u/%2u/%2u/%2u%n", &event->year, &event->month,
            &event->day, &event->province, &n) != 4 || n <= 0) return FALSE;
        text += n;
        if (!*text) break;
        if (*text++ != ';') return FALSE;
    }
    if (!valid_campaign_invasion(options)) return FALSE;
    *out = options;
    return TRUE;
}

#ifdef THEOCRACY_CAMPAIGN_PREVIEW
static CampaignInvasion campaign_pending_invasion, campaign_draft_invasion, campaign_active_invasion;
static BOOL campaign_schedule_invasion, campaign_invasion_hooks_ready;
static int campaign_landing_override = -1;

static void set_campaign_landfall_timer(unsigned char *timer, CampaignLandfall event) {
    unsigned date[] = {event.year, event.month - 1, event.day - 1};
    memcpy(timer + 4, date, sizeof date);
    timer[0x18] = 0xff;
    timer[0x19] = 0;
    timer[0x1a] = 1;
}

static unsigned __cdecl choose_campaign_landing(void) {
    if (campaign_landing_override >= 0)
        return (unsigned)campaign_landing_override;
    return ((unsigned (__cdecl *)(void))0x004bd4d0)();
}

static unsigned char __thiscall campaign_spanish_schedule_fixed(void *handler) {
    if (campaign_active_invasion.year || campaign_active_invasion.landfall_count) return 1;
    return ((unsigned char (__thiscall *)(void *))0x004b1f90)(handler);
}

static void __thiscall campaign_spanish_keep_dates(void *handler, int offset) {
    if (!campaign_active_invasion.year && !campaign_active_invasion.landfall_count)
        ((SetValue)0x004b1ff0)(handler, offset);
}

static void dispatch_campaign_invasion(void *timer, GameMethod stock) {
    if (!campaign_active_invasion.count) {
        stock(timer);
        return;
    }
    unsigned candidates[ARRAYSIZE(campaign_landing_coasts)];
    unsigned size = 0, first = campaign_active_invasion.province;
    for (unsigned i = 0; i < ARRAYSIZE(campaign_landing_coasts); ++i)
        if (campaign_landing_coasts[i] + 1 != first)
            candidates[size++] = campaign_landing_coasts[i];
    for (unsigned i = 0; i < campaign_active_invasion.count; ++i) {
        unsigned coast;
        if (i == 0 && first) coast = first - 1;
        else {
            unsigned n = ((unsigned (__cdecl *)(unsigned, unsigned))0x00431dd0)(0, size - 1);
            coast = candidates[n];
            candidates[n] = candidates[--size];
        }
        campaign_landing_override = (int)coast;
        if (i == 0) {
            stock(timer);
        } else {
            // Only the real first landing advances the wave timer and plays its movie.
            unsigned char extra[0x1f];
            memcpy(extra, timer, sizeof extra);
            memset(extra + 0x1b, 0, 4);
            ((GameMethod)0x004bd760)(extra);
        }
        campaign_landing_override = -1;
    }
}

static void __thiscall dispatch_first_campaign_invasion(void *timer) {
    const CampaignInvasion *schedule = &campaign_active_invasion;
    if (schedule->landfall_count) {
        unsigned char *native = timer;
        unsigned date[3];
        memcpy(date, native + 4, sizeof date);
        unsigned due = campaign_landfall_order((CampaignLandfall){date[0], date[1] + 1, date[2] + 1, 0});
        unsigned i = 0;
        while (i < schedule->landfall_count && campaign_landfall_order(schedule->landfalls[i]) < due) ++i;
        for (; i < schedule->landfall_count && campaign_landfall_order(schedule->landfalls[i]) == due; ++i) {
            unsigned char copy[0x1f];
            memcpy(copy, native, sizeof copy);
            if (i) memset(copy + 0x1b, 0, 4);
            campaign_landing_override = (int)schedule->landfalls[i].province - 1;
            ((GameMethod)(i ? 0x004bd760 : 0x004bd5c0))(copy);
            campaign_landing_override = -1;
        }
        if (i < schedule->landfall_count) {
            set_campaign_landfall_timer(native, schedule->landfalls[i]);
        } else {
            native[0x19] = 1;
            unsigned char *realm = *(void **)0x006115e8;
            if (realm) {
                unsigned threshold = 2 * *(const unsigned *)0x005d8190;
                memcpy(realm + 0x7f4, &threshold, sizeof threshold);
            }
        }
        return;
    }
    dispatch_campaign_invasion(timer, (GameMethod)0x004bd5c0);
}

static void __thiscall dispatch_later_campaign_invasion(void *timer) {
    if (campaign_active_invasion.landfall_count) return;
    dispatch_campaign_invasion(timer, (GameMethod)0x004bd760);
}

static void install_campaign_invasion(void) {
    const void *first = dispatch_first_campaign_invasion, *later = dispatch_later_campaign_invasion;
    unsigned *first_slot = (void *)0x00586f8c, *later_slot = (void *)0x00586fac;
    if (campaign_invasion_hooks_ready || *first_slot != 0x004bd5c0 || *later_slot != 0x004bd760)
        return;
    if (!realm_redirect(0x004bd5de, 0x004bd4d0, choose_campaign_landing) ||
        !realm_redirect(0x004bd77f, 0x004bd4d0, choose_campaign_landing) ||
        !realm_redirect(0x00519226, 0x004b1f90, campaign_spanish_schedule_fixed) ||
        !realm_redirect(0x0051929e, 0x004b1ff0, campaign_spanish_keep_dates))
        return;
    campaign_invasion_hooks_ready = realm_patch(first_slot, &first, sizeof first)
        && realm_patch(later_slot, &later, sizeof later);
}

static unsigned campaign_invasion_day(CampaignInvasion options) {
    typedef void *(__thiscall *ConstructDate)(void *, unsigned, unsigned, unsigned);
    unsigned char date[0x18] __attribute__((aligned(4)));
    CampaignLandfall first = options.landfall_count ? options.landfalls[0]
        : (CampaignLandfall){options.year, options.month, options.day, options.province};
    ((ConstructDate)0x0053c2b0)(date, first.year, first.month - 1, first.day - 1);
    return ((unsigned (__thiscall *)(void *))0x0053c360)(date);
}

static void schedule_campaign_invasion(const unsigned char *realm) {
    if (!campaign_schedule_invasion || !campaign_invasion_hooks_ready || !realm)
        return;
    campaign_schedule_invasion = FALSE;
    void *handler;
    memcpy(&handler, realm + 0x1f33f, sizeof handler);
    if (!handler) return;
    unsigned char *timers = *(void **)((unsigned char *)handler + 8);
    unsigned char *first = timers ? *(void **)(timers + 8) : NULL;
    unsigned char *later = timers ? *(void **)(timers + 12) : NULL;
    if (!first || !later) return;
    if (campaign_active_invasion.landfall_count) {
        set_campaign_landfall_timer(first, campaign_active_invasion.landfalls[0]);
        // The stock handler initializes an uninitialized timer every time it
        // advances. Keep the unused timer initialized and already consumed.
        later[0x18] = 0xff;
        later[0x19] = later[0x1a] = 1;
        return;
    }
    if (!campaign_active_invasion.year) return;
    unsigned today = ((unsigned (__thiscall *)(const void *))0x004420a0)(realm);
    unsigned arrival = campaign_invasion_day(campaign_active_invasion);
    ((SetValue)0x004b1ff0)(handler, arrival > today ? arrival - today : 1);
    first[0x18] = later[0x18] = 0xff;
    first[0x19] = later[0x19] = 0;
    first[0x1a] = later[0x1a] = 1;
}
#endif
#endif
