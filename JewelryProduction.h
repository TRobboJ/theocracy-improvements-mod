#ifndef THEOCRACY_JEWELRY_PRODUCTION_H
#define THEOCRACY_JEWELRY_PRODUCTION_H

static unsigned jewelry_field(const unsigned char *object, unsigned offset) {
    unsigned value;
    memcpy(&value, object + offset, sizeof value);
    return value;
}

static unsigned jewelry_capacity(unsigned supply, unsigned cost, unsigned batches) {
    return cost ? min(supply / cost, batches) : batches;
}

/* Forecast the batches the native workshop tick can actually complete. */
static double __thiscall jewelry_monthly_output(const unsigned char *workshop, unsigned period) {
    typedef unsigned short (__thiscall *Staff)(const void *, unsigned);
    typedef unsigned (__thiscall *Goods)(const void *, unsigned);
    typedef unsigned char (__thiscall *WorkerCategory)(const void *);
    void *const *methods = *(void *const *const *)workshop;
    unsigned worker_category = ((WorkerCategory)methods[0x50 / 4])(workshop);
    if (worker_category == 0x2a) return 0;
    Staff staff = (Staff)0x00412320;
    unsigned slaves = staff(workshop, 25), jewelers = staff(workshop, worker_category);
    unsigned clock_scale = *(const unsigned *)0x006bd3a0;
    const void *province = *(const void *const *)(workshop + 0x36);
    if (!slaves || !clock_scale || !province) return 0;
    unsigned slave_interval = jewelry_field(workshop, 0x16f) / clock_scale / 10;
    unsigned jeweler_interval = jewelry_field(workshop, 0x173) / clock_scale / 10;
    if (!slave_interval || !jeweler_interval) return 0;
    unsigned cycle = slave_interval * jeweler_interval
        / (jewelers * slave_interval + slaves * jeweler_interval);
    if (!cycle) return 0;
    unsigned batches = (period / clock_scale / 10 + jewelry_field(workshop, 0x177)) / cycle;
    Goods goods = (Goods)(*(void *const *const *)province)[0x110 / 4];
    unsigned jade = goods(province, 5), gold = goods(province, 4);
    const unsigned *recipes = (const unsigned *)0x005d8e64;
    unsigned combined = min(jewelry_capacity(jade, recipes[0], batches),
                            jewelry_capacity(gold, recipes[1], batches));
    batches -= combined;
    jade -= combined * recipes[0];
    gold -= combined * recipes[1];
    unsigned jade_only = jewelry_capacity(jade, recipes[3], batches);
    batches -= jade_only;
    unsigned gold_only = jewelry_capacity(gold, recipes[5], batches);
    return (double)combined * recipes[2] + (double)jade_only * recipes[4]
        + (double)gold_only * recipes[6];
}

static void __thiscall set_jewelry_forecast_hint(void *control, const char *stock_hint) {
    typedef void (__thiscall *SetHint)(void *, const char *);
    (void)stock_hint;
    ((SetHint)0x0044d6d0)(control, "Monthly estimate with current gold and jade stocks.");
}

static void install_jewelry_production(void) {
    // The tick already handles a workshop staffed only by slaves. Its opening
    // branch skipped that path whenever the jeweler count happened to be zero.
    unsigned char *gate = (void *)0x0046fd5e;
    unsigned *forecast_slot = (void *)(0x00581c50 + 0x5c);
    const unsigned char stock[] = {0x0f, 0x84, 0x8e, 0x02, 0, 0};
    const unsigned char allow_slaves[] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    const void *forecast = jewelry_monthly_output;
    if (*forecast_slot != 0x00470000 || memcmp(gate, stock, sizeof stock)) return;
    if (!realm_patch(gate, allow_slaves, sizeof allow_slaves)) return;
    if (!realm_patch(forecast_slot, &forecast, sizeof forecast)) {
        realm_patch(gate, stock, sizeof stock);
        return;
    }
    realm_redirect(0x00507c12, 0x0044d6d0, set_jewelry_forecast_hint);
}

#endif
