#ifndef THEOCRACY_CAMPAIGN_ROAD_PLAN_H
#define THEOCRACY_CAMPAIGN_ROAD_PLAN_H

typedef struct {
    GamePoint *points;
    unsigned count;
} CampaignRoadPlan;

static BOOL campaign_road_allows_transit(unsigned first, unsigned last) {
    enum { SILVERSAND = 12, TLALOCS_COAST = 18, SPEARHILLS = 24, TUAPS_DAM = 29, SWORD_RING = 36 };
    unsigned low = min(first, last), high = max(first, last);
    return low == SILVERSAND &&
        (high == TLALOCS_COAST || high == SPEARHILLS || high == TUAPS_DAM || high == SWORD_RING);
}

static BOOL campaign_road_step_allowed(unsigned province, unsigned previous,
                                       unsigned first, unsigned last, BOOL transit) {
    if (province == last) return TRUE;
    if (previous == last) return FALSE;
    if (province == first) return !transit || previous == first;
    return transit && province < PROPHECY_PROVINCE_COUNT;
}

/* Native road arrays omit the town anchors and meet each anchor diagonally. */
static BOOL valid_campaign_road_points(const unsigned char *index, GamePoint start, GamePoint end,
                                       unsigned first, unsigned last, CampaignRoadPlan plan) {
    typedef unsigned char (__thiscall *ProvinceAt)(const void *, const GamePoint *);
    if (!plan.points || plan.count < 2 || plan.count > 65536 || first == last) return FALSE;
    unsigned height = campaign_road_word(index), current = first;
    BOOL transit = campaign_road_allows_transit(first, last);
    if (!height || height > 1024) return FALSE;
    GamePoint previous = start;
    for (unsigned i = 0; i <= plan.count; ++i) {
        GamePoint point = i == plan.count ? end : plan.points[i];
        if (point.x < 0 || point.y < 0 || point.x >= 1024 || (unsigned)point.y >= height) return FALSE;
        const unsigned char *row = index + 4 + point.y * 204;
        unsigned intervals = campaign_road_word(row);
        if (!intervals || intervals > 40 || (unsigned)point.x > campaign_road_word(row + 4 + (intervals - 1) * 5))
            return FALSE;
        LONG dx = labs(point.x - previous.x), dy = labs(point.y - previous.y);
        if (dx > 1 || dy > 1 || (!dx && !dy) || ((!i || i == plan.count) && (!dx || !dy))) return FALSE;
        unsigned province = ((ProvinceAt)0x00517c10)(index, &point);
        if (!campaign_road_step_allowed(province, current, first, last, transit)) return FALSE;
        if ((!i && province != first) || (i == plan.count && current != last)) return FALSE;
        if ((point.x == start.x && point.y == start.y)
            || (i != plan.count && point.x == end.x && point.y == end.y)) return FALSE;
        current = province;
        previous = point;
    }
    return current == last;
}

static CampaignRoadPlan plan_campaign_road(const unsigned char *index, GamePoint start,
                                           GamePoint end, unsigned first, unsigned last, BOOL steer,
                                           BOOL transit) {
    typedef unsigned char (__thiscall *ProvinceAt)(const void *, const GamePoint *);
    enum { ROW_STRIDE = 204, MAX_INTERVALS = 40, MAX_EXTENT = 1024 };
    CampaignRoadPlan result = {0};
    unsigned height = campaign_road_word(index), width = 0;
    if (!height || height > MAX_EXTENT || start.x < 0 || start.y < 0 || end.x < 0 || end.y < 0
        || (unsigned)start.y >= height || (unsigned)end.y >= height || first == last)
        return result;
    unsigned row_width[MAX_EXTENT];
    for (unsigned y = 0; y < height; ++y) {
        const unsigned char *row = index + 4 + y * ROW_STRIDE;
        unsigned count = campaign_road_word(row);
        if (!count || count > MAX_INTERVALS) return result;
        unsigned edge = campaign_road_word(row + 4 + (count - 1) * 5);
        if (edge >= MAX_EXTENT) return result;
        row_width[y] = edge + 1;
        if (row_width[y] > width) width = row_width[y];
    }
    if ((unsigned)start.x >= row_width[start.y] || (unsigned)end.x >= row_width[end.y])
        return result;
    ProvinceAt province_at = (ProvinceAt)0x00517c10;
    if (province_at(index, &start) != first || province_at(index, &end) != last)
        return result;
    size_t total = (size_t)width * height;
    HANDLE heap = GetProcessHeap();
    unsigned *queue = HeapAlloc(heap, 0, total * sizeof(*queue));
    unsigned *parent = HeapAlloc(heap, 0, total * sizeof(*parent));
    if (!queue || !parent) goto cleanup;
    memset(parent, 0xff, total * sizeof(*parent));
    unsigned source = start.y * width + start.x, destination = end.y * width + end.x;
    unsigned read = 0, written = 1;
    LONG bearing_x = end.x - start.x, bearing_y = end.y - start.y;
    LONG span = max(labs(bearing_x), labs(bearing_y));
    parent[source] = source;
    queue[0] = source;
    while (read < written && parent[destination] == UINT32_MAX) {
        unsigned current = queue[read++];
        GamePoint at = {current % width, current / width};
        unsigned current_province = province_at(index, &at);
        unsigned order[9];
        LONG score[9];
        for (unsigned i = 0; i < ARRAYSIZE(order); ++i) {
            order[i] = i;
            if (!steer) continue;
            LONG dx = (LONG)(i % 3) - 1, dy = (LONG)(i / 3) - 1;
            LONG from_x = at.x + dx - start.x, from_y = at.y + dy - start.y;
            LONG forward = (from_x * bearing_x + from_y * bearing_y) / span;
            LONG bend = 0;
            if (span >= 30 && forward > 8 && forward < span - 8) {
                LONG phase = (forward - 8) % 24;
                bend = (phase < 12 ? phase : 24 - phase) / 3;
                if (((forward - 8) / 24) % 2) bend = -bend;
            }
            LONG lateral = from_y * bearing_x - from_x * bearing_y;
            LONG distance = labs(end.x - at.x - dx) + labs(end.y - at.y - dy);
            score[i] = distance * span / 2 + labs(lateral - bend * span);
            for (unsigned j = i; j && score[order[j]] < score[order[j - 1]]; --j) {
                unsigned temp = order[j];
                order[j] = order[j - 1];
                order[j - 1] = temp;
            }
        }
        for (unsigned i = 0; i < ARRAYSIZE(order); ++i) {
                LONG dx = (LONG)(order[i] % 3) - 1, dy = (LONG)(order[i] / 3) - 1;
                GamePoint next = {at.x + dx, at.y + dy};
                if (next.y < 0 || (unsigned)next.y >= height || next.x < 0
                    || (unsigned)next.x >= row_width[next.y]) continue;
                unsigned slot = next.y * width + next.x;
                if (parent[slot] != UINT32_MAX || ((current == source || slot == destination) && (!dx || !dy)))
                    continue;
                unsigned province = province_at(index, &next);
                if (!campaign_road_step_allowed(province, current_province, first, last, transit))
                    continue;
                if ((current == source && province != first) || (slot == destination && current_province != last))
                    continue;
                parent[slot] = current;
                queue[written++] = slot;
        }
    }
    if (parent[destination] != UINT32_MAX) {
        unsigned count = 0;
        for (unsigned i = parent[destination]; i != source; i = parent[i])
            ++count;
        if (count >= 2 && count <= 65536) {
            result.points = HeapAlloc(heap, 0, count * sizeof(*result.points));
            if (result.points) {
                result.count = count;
                for (unsigned i = parent[destination]; i != source; i = parent[i])
                    result.points[--count] = (GamePoint){i % width, i / width};
            }
        }
    }
cleanup:
    if (queue) HeapFree(heap, 0, queue);
    if (parent) HeapFree(heap, 0, parent);
    return result;
}

#endif
