/*
 * MAP, as the DSO203's MAP mode: the signal's level as a colour, black (the bottom of the converter's range,
 * the bottom of the plot) through blue, cyan, green, yellow and red to white (the top). Two kinds of rows:
 *
 *   Records (setting 1 = 0): each record adds one row, the ten divisions around its trigger (the screen's
 *            time window), the newest under the ones before. A white sweep line marks where the next one
 *            goes; at the bottom it starts again at the top and replaces the oldest rows. A steady signal
 *            draws vertical bands, jitter blurs them, drift slants them, a glitch or a missing pulse is a
 *            row of another colour. The rows are kept while the plugin runs and drawn again with each record;
 *            they start again when the time scale, the sample rate or a setting changes.
 *   Slices  (setting 1 = 1): one record cut into slices of one division (or of Row ms + Row plus us), one row
 *            each. With Align trig a slice starts at the trigger, so a signal that repeats once a slice
 *            stands still.
 *
 * The instrument hands the record over in blocks of 512 samples with 4096 instructions each (docs/PLUGINS.md).
 * A row is never closer than MIN_STEP samples to the next one, so two rows never end in one block: of shorter
 * slices only every second, third... is drawn. A pixel is the mean of four samples spread over it once it
 * covers sixteen or more.
 */
#include "osc_plugin.h"

#define WIDTH OSC_CANVAS_WIDTH
#define HEIGHT OSC_CANVAS_HEIGHT
#define DIVISIONS 10u      /* Of the screen, across. */
#define MIN_STEP 540u      /* Samples between drawn rows. Above 512: two rows never end in one block. */
#define MAX_STRETCH 2u     /* Picture rows a slice of a short record may fill. */
#define POSITION_BITS 12u  /* Record positions are fixed point: 524288 samples fit 32 bits. */
#define LEVELS 64u
#define COPY_ROWS 14u       /* Kept rows given to the picture in a step (records). */
#define STEP_PIXELS 96u     /* Records: pixels drawn in a step at most. */

enum { RECORDS = 0, SLICES = 1 };
#define NONE 0xFFFFFFFFu

static struct {
    uint32_t kind;
    double step;       /* Samples from one drawn row to the next, exact. */
    uint32_t pixel;    /* Samples of one pixel, in fixed point. */
    uint32_t position; /* The next pixel's place in the record, in fixed point. */
    uint32_t first;    /* Where the first row starts. */
    uint32_t x, row, rows, stretch;
    bool mean;         /* A pixel is wide enough to average four samples. */
    bool aligned;
    bool ready;        /* Records: the record's row is complete (kept at kept.next). */
    bool fresh;        /* Records: it and the sweep line have gone to the picture. */
    bool coloured;     /* The colour table is made (once). */
    uint32_t limit;    /* draw() stops at this pixel. */
    double row_time;
    uint32_t skipped;
    uint8_t line[WIDTH];
    uint8_t colour[LEVELS]; /* By the upper six bits of a code. */
} map;

/* Records: the rows kept from the records before, where the next one goes and how many there are. */
static struct {
    uint8_t rows[HEIGHT][WIDTH];
    uint32_t next, filled, copied; /* copied: kept rows given to this job's picture so far. */
    double rate, div, p1, p2;      /* What they were drawn with. */
} kept;

/* Records: the rest of a block whose pixels did not fit its step. */
static struct {
    uint8_t samples[OSC_BLOCK_SAMPLES];
    uint32_t offset, count;
} held;

/* Black, blue, cyan, green, yellow, red, white. */
#define C(r, g, b) OSC_RGB332(r, g, b)
static const uint8_t heat[32] = {
    C(0, 0, 0),      C(0, 0, 64),     C(0, 0, 128),    C(0, 0, 192),    C(0, 0, 255),    C(0, 32, 255),   C(0, 64, 255),
    C(0, 96, 255),   C(0, 128, 255),  C(0, 160, 255),  C(0, 192, 255),  C(0, 255, 255),  C(0, 255, 192),  C(0, 255, 128),
    C(0, 255, 64),   C(0, 255, 0),    C(64, 255, 0),   C(96, 255, 0),   C(128, 255, 0),  C(192, 255, 0),  C(224, 255, 0),
    C(255, 255, 0),  C(255, 192, 0),  C(255, 160, 0),  C(255, 128, 0),  C(255, 96, 0),   C(255, 64, 0),   C(255, 0, 0),
    C(255, 64, 64),  C(255, 128, 128), C(255, 192, 192), C(255, 255, 255)};
#define SWEEP C(255, 255, 255)

/* The converter's whole range, as the plot's height: its V/div and position decide which voltage is which colour. */
static void colours(void) {
    for (unsigned i = 0; i < LEVELS; ++i) map.colour[i] = heat[i >> 1];
}

/* False: this record cannot be drawn, the status says why. */
static bool begin(const OscInput *in) {
    const uint32_t total = in->total;
    const double rate = in->sample_rate, div = in->seconds_per_div > 0 ? in->seconds_per_div : total / rate / DIVISIONS;
    const bool records = in->params[0] < .5;
    map.kind = records ? RECORDS : SLICES;
    map.aligned = in->params[3] >= .5 && in->trigger != OSC_NO_TRIGGER && in->trigger < total;
    double slice;
    uint32_t first = 0;
    if (records) {
        if (total <= OSC_BLOCK_SAMPLES) return osc_status("Records need more than 512 points"), false;
        /* The screen's ten divisions around the trigger, inside the record. */
        slice = DIVISIONS * div * rate;
        if (slice > total) slice = total;
        const double middle = in->trigger != OSC_NO_TRIGGER && in->trigger < total ? in->trigger : total / 2.0;
        double start = middle - slice / 2;
        if (start + slice > total) start = total - slice;
        first = start > 0 ? (uint32_t)start : 0;
        if (kept.rate != rate || kept.div != div || kept.p1 != 0 || kept.p2 != 0 || kept.filled > HEIGHT) {
            kept.next = kept.filled = 0;
            kept.rate = rate; kept.div = div; kept.p1 = kept.p2 = 0;
        }
    } else {
        slice = (in->params[1] * 1e-3 + in->params[2] * 1e-6) * rate; /* Samples a row. */
        if (slice <= 0) slice = div * rate;
        if (map.aligned) {
            /* A slice starts at the trigger: the first one as many whole slices before it as fit. */
            const uint32_t before = (uint32_t)(in->trigger / slice);
            const double start = in->trigger - before * slice;
            first = start > 0 ? (uint32_t)start : 0;
        }
        /* None in the first block: begin() took its share of the step. Whole slices later, the alignment stays. */
        if (first < in->count) first = (uint32_t)(first + (__builtin_floor((in->count - first) / slice) + 1) * slice);
        kept.rate = -1; /* The records' rows are of no use after slices. */
    }
    if (slice < 16) return osc_status("Row time is too short for this sample rate"), false;
    if (first + slice > total) return osc_status("The record is shorter than one row"), false;
    const uint32_t every = records || slice >= MIN_STEP ? 1 : (uint32_t)((MIN_STEP - 1) / slice) + 1;
    map.skipped = every - 1;
    map.step = slice * every;
    map.row_time = slice / rate;
    if (records) map.rows = 1, map.stretch = 1;
    else {
        const double fit = (total - first - slice) / map.step + 1;
        map.rows = fit > HEIGHT ? HEIGHT : (uint32_t)fit;
        map.stretch = HEIGHT / map.rows;
        if (map.stretch > MAX_STRETCH) map.stretch = MAX_STRETCH;
    }
    map.pixel = (uint32_t)(slice * ((1u << POSITION_BITS) / (double)WIDTH));
    map.mean = map.pixel >= 16u << POSITION_BITS;
    map.first = first;
    map.position = first << POSITION_BITS;
    map.x = map.row = 0;
    map.ready = map.fresh = false;
    map.limit = WIDTH;
    held.count = 0;
    kept.copied = 0;
    if (!map.coloured) colours(), map.coloured = true;
    return true;
}

/*
 * Records: the picture is drawn again for every record (it starts black), so each step gives it the next
 * COPY_ROWS kept rows, in order. The new row (at kept.next) and the sweep line under it go out once the
 * row is complete: in the run that holds them, or by themselves if that run went out before. A step draws
 * one run of rows. True: a run went out.
 */
static bool emit_rows(bool last, uint32_t most) {
    const uint32_t next = kept.next, sweep = next + 1 < HEIGHT ? next + 1 : NONE;
    const uint32_t filled = map.ready && kept.filled < HEIGHT && next >= kept.filled ? next + 1 : kept.filled;
    if (map.ready && !map.fresh && (last || kept.copied > next || kept.copied >= filled)) {
        uint8_t *out = osc_rows(next, sweep == NONE ? 1 : 2);
        __builtin_memcpy(out, kept.rows[next], WIDTH);
        if (sweep != NONE) __builtin_memset(out + WIDTH, SWEEP, WIDTH);
        map.fresh = true;
        return true;
    }
    if (kept.copied >= filled) return false;
    uint32_t count = filled - kept.copied;
    if (count > most) count = most;
    uint8_t *out = osc_rows(kept.copied, count);
    __builtin_memcpy(out, kept.rows[kept.copied], count * WIDTH);
    if (map.ready && sweep != NONE && sweep >= kept.copied && sweep < kept.copied + count)
        __builtin_memset(out + (sweep - kept.copied) * WIDTH, SWEEP, WIDTH);
    if (map.ready && next >= kept.copied && (sweep == NONE ? next : sweep) < kept.copied + count) map.fresh = true;
    kept.copied += count;
    return true;
}
/* Records: all of the picture is out. */
static bool records_done(void) {
    const uint32_t filled = kept.filled < HEIGHT && kept.next >= kept.filled ? kept.next + 1 : kept.filled;
    return map.ready && map.fresh && kept.copied >= filled;
}

static uint32_t finish(void) {
    const double ms = map.row_time * 1e3;
    if (ms < 1) osc_readout("Row", ms * 1e3, 2, "us");
    else osc_readout("Row", ms, 3, "ms");
    if (map.kind == RECORDS) {
        osc_readout("Records", kept.filled, 0, "");
        osc_status("One row a record, the newest above the line");
    } else {
        osc_readout("Rows", map.row, 0, "");
        if (map.skipped) osc_status("Rows are close: some slices are skipped");
        else if (map.aligned) osc_status("Slices aligned on the trigger");
        else osc_status("Each row is the next slice");
    }
    return OSC_DONE;
}

/* Records: the record's row becomes a kept one; the next record's goes under it. */
static uint32_t finish_record(void) {
    if (map.ready) {
        if (kept.filled < HEIGHT && kept.next >= kept.filled) kept.filled = kept.next + 1;
        kept.next = (kept.next + 1) % HEIGHT;
    }
    return finish();
}

/* Draws from `at` on, a position inside the block, up to the end of the row or of the block. */
static uint32_t draw(const uint8_t *samples, uint32_t at, uint32_t end) {
    const uint32_t pixel = map.pixel, width = map.limit < WIDTH ? map.limit : WIDTH;
    uint32_t x = map.x;
    if (map.mean) {
        const uint32_t quarter = pixel >> 2, last = end - 1;
        /* Four samples spread over the pixel. The ones past this block repeat its last one. */
        for (; x < width && at < end; ++x, at += pixel) {
            const uint32_t b = at + quarter, c = b + quarter, d = c + quarter;
            const uint32_t sum = samples[at >> POSITION_BITS] + samples[(b < end ? b : last) >> POSITION_BITS] +
                                 samples[(c < end ? c : last) >> POSITION_BITS] + samples[(d < end ? d : last) >> POSITION_BITS];
            map.line[x] = map.colour[sum >> 4];
        }
    } else {
        /* Four pixels at a time: their distances from the first one stay the same to within a sample. */
        const uint32_t second = pixel >> POSITION_BITS, third = 2 * pixel >> POSITION_BITS, fourth = 3 * pixel >> POSITION_BITS;
        for (const uint32_t four = 4 * pixel; x + 4 <= width && at + four < end; x += 4, at += four) {
            const uint8_t *const from = samples + (at >> POSITION_BITS);
            uint8_t *const out = map.line + x;
            out[0] = map.colour[from[0] >> 2];
            out[1] = map.colour[from[second] >> 2];
            out[2] = map.colour[from[third] >> 2];
            out[3] = map.colour[from[fourth] >> 2];
        }
        for (; x < width && at < end; ++x, at += pixel) map.line[x] = map.colour[samples[at >> POSITION_BITS] >> 2];
    }
    map.x = x;
    return at;
}

OSC_STEP uint32_t map_step(uint32_t input_bytes) {
    (void)input_bytes;
    const OscInput *in = osc_input();
    const bool last = in->flags & OSC_INPUT_LAST;
    if (in->flags & OSC_INPUT_FIRST && !begin(in)) return OSC_DONE;
    const uint32_t start = in->offset << POSITION_BITS, end = in->count << POSITION_BITS;
    if (map.kind == RECORDS) {
        uint32_t most = COPY_ROWS;
        if (!map.ready) {
            /* At most STEP_PIXELS pixels a step (a short window gives all of a row in one block): what is left
             * of a block is held and drawn in the next step, before the block of that one. */
            const uint32_t before = map.x;
            map.limit = map.x + (in->flags & OSC_INPUT_FIRST ? STEP_PIXELS * 2 / 3 : STEP_PIXELS); /* begin() took a share of the first. */
            if (held.count) {
                const uint32_t from = held.offset << POSITION_BITS;
                map.position = from + draw(held.samples, map.position - from, held.count << POSITION_BITS);
                if (map.x >= WIDTH || map.position - from >= held.count << POSITION_BITS) held.count = 0;
            }
            if (!held.count && map.x < WIDTH) {
                map.position = start + draw(in->samples, map.position - start, end);
                if (map.x < WIDTH && map.x >= map.limit && map.position - start < end && !last) {
                    __builtin_memcpy(held.samples, in->samples, in->count);
                    held.offset = in->offset; held.count = in->count;
                }
            }
            map.limit = WIDTH;
            if (map.x >= WIDTH || (last && map.x)) {
                /* Complete (a record that ends inside the row repeats its last pixel). */
                for (uint32_t x = map.x; x < WIDTH; ++x) map.line[x] = map.line[x - 1];
                __builtin_memcpy(kept.rows[kept.next], map.line, WIDTH);
                map.ready = true;
                held.count = 0;
            }
            if (map.x != before || in->flags & OSC_INPUT_FIRST) most = 0; /* Pixels took the step. */
        }
        if (most || map.ready) emit_rows(last, most ? most : COPY_ROWS / 4);
        if (last || records_done()) return finish_record();
        return OSC_MORE;
    }
    /* Slices: a row may end and the next one begin in this block. */
    while (map.position - start < end) {
        map.position = start + draw(in->samples, map.position - start, end);
        if (map.x < WIDTH) break;
        uint8_t *out = osc_rows(map.row * map.stretch, map.stretch);
        for (unsigned i = 0; i < map.stretch; ++i, out += WIDTH) __builtin_memcpy(out, map.line, WIDTH);
        if (++map.row == map.rows) return finish();
        map.x = 0;
        map.position = (uint32_t)((map.first + map.row * map.step) * (1u << POSITION_BITS));
    }
    return last ? finish() : OSC_MORE;
}
