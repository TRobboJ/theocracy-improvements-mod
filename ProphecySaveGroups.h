#ifndef THEOCRACY_PROPHECY_SAVE_GROUPS_H
#define THEOCRACY_PROPHECY_SAVE_GROUPS_H

#include <stddef.h>
#include <string.h>

/* Return the original length unless all 44 disjoint province lists are
   identified at one consistent repeat count. Keep the first group. */
static size_t collapse_prophecy_groups(unsigned char *data, size_t length)
{
    enum { province_count = 44, record_bytes = 17, max_repeats = 63 };
    struct Run { size_t offset, end; unsigned width; };
    struct Candidate {
        unsigned count, wide;
        int overlaps;
        struct Run runs[province_count];
    } candidates[max_repeats + 1] = {0};

    if (length < 76 || memcmp(data + 64, "theosg42\0\0\0\0", 12) != 0)
        return length;

    for (size_t offset = 72; offset < length; ++offset) {
        unsigned count = data[offset];
        const unsigned char *block = data + offset + 1;
        if (count * record_bytes > length - offset - 1)
            continue;
        for (unsigned width = 4; width <= 5; ++width) {
            if (count < 2 * width || count % width)
                continue;
            unsigned repeats = count / width;
            size_t group_bytes = width * record_bytes;
            unsigned group = 1;
            while (group < repeats &&
                   memcmp(block, block + group * group_bytes, group_bytes) == 0)
                ++group;
            if (group != repeats)
                continue;
            unsigned distinct = 0;
            unsigned char seen[256] = {0};
            for (size_t i = 0; i < group_bytes; ++i)
                if (!seen[block[i]]++)
                    ++distinct;
            if (distinct <= 3)
                continue;

            struct Candidate *candidate = &candidates[repeats];
            if (candidate->count <= province_count)
                ++candidate->count;
            if (candidate->count > province_count)
                continue;
            unsigned index = candidate->count - 1;
            if (index && candidate->runs[index - 1].end > offset)
                candidate->overlaps = 1;
            candidate->wide += width == 5;
            candidate->runs[index] = (struct Run){offset, offset + 1 + count * record_bytes, width};
        }
    }

    const struct Candidate *match = NULL;
    for (unsigned i = 2; i <= max_repeats; ++i) {
        const struct Candidate *candidate = &candidates[i];
        if (candidate->count != province_count || candidate->wide != 1)
            continue;
        if (match || candidate->overlaps)
            return length;
        match = candidate;
    }
    if (!match)
        return length;

    size_t read = 0, write = 0;
    for (unsigned i = 0; i < province_count; ++i) {
        const struct Run *run = &match->runs[i];
        size_t gap = run->offset - read;
        memmove(data + write, data + read, gap);
        write += gap;
        data[write++] = (unsigned char)run->width;
        size_t group_bytes = run->width * record_bytes;
        memmove(data + write, data + run->offset + 1, group_bytes);
        write += group_bytes;
        read = run->end;
    }
    memmove(data + write, data + read, length - read);
    return write + length - read;
}

#endif
