/* gfx_d3d12_mo_match.h: an include unit of gfx_d3d12.c (in its scope: MoEntry, g_mo, g_serial, MO_CHAR_JUMP). mo_draw's matching
 * of a draw to the frame before's: the hash its keys are made by (mo_hash), and a character's part found by where it stands
 * (mo_part_add, mo_nearest). Out of gfx_d3d12.c for its length (tools\lint filelen).
 *   Both were most of what DLSS or FSR cost the render thread in a crowd (2026-12-11, Lower Jeuno, 1,770 parts a frame: about
 * 2.8 ms of a 28 ms frame in mo_draw and what it calls). The hash was FNV-1a a byte at a time, a 64-bit multiply each in a
 * 32-bit build (60 a part); a part's match asked the frame before's table (MO_SLOTS entries of 136 bytes, a cache miss a
 * probe) for every part alike, so a crowd in the same gear cost its square. */
#pragma once

static uint32_t mo_rotl(uint32_t x, int r)
{
    return x << r | x >> (32 - r);
}

static uint32_t mo_fmix(uint32_t h)
{
    h ^= h >> 16, h *= 0x85EBCA6Bu;
    h ^= h >> 13, h *= 0xC2B2AE35u;
    return h ^ h >> 16;
}

/* n bytes at p hashed on from h: two 32-bit lanes (MurmurHash3's rounds, each its own constants, the second taking the first
 * in), a word at a time. Its keys live for a frame or two in this process's tables, never in a file */
static uint64_t mo_hash(const void* p, size_t n, uint64_t h)
{
    const uint8_t* b = (const uint8_t*)p;
    uint32_t a = (uint32_t)h, c = (uint32_t)(h >> 32);
    for (size_t left = n; left;)
    {
        const size_t take = left < 4 ? left : 4;
        uint32_t w = 0;
        memcpy(&w, b, take);
        b += take, left -= take;
        uint32_t k = w * 0xCC9E2D51u;
        k = mo_rotl(k, 15) * 0x1B873593u;
        a = mo_rotl(a ^ k, 13) * 5u + 0xE6546B64u;
        k = (w ^ a) * 0x239B961Bu;
        k = mo_rotl(k, 16) * 0xAB0E9789u;
        c = mo_rotl(c ^ k, 11) * 5u + 0x561CCD1Bu;
    }
    a = mo_fmix(a ^ (uint32_t)n);
    c = mo_fmix(c ^ a);
    return (uint64_t)c << 32 | a;
}

/* how far the one of n positions that moved the most went between b and a, squared: every vertex of every character, every frame,
 * four at a time (a NaN left out, as a compare leaves it) */
static float mo_most(const float* a, const float* b, uint32_t n)
{
    float most = 0.0f;
    uint32_t i = 0;
#ifdef GFX_BYTES_SSE
    __m128 m = _mm_setzero_ps();
    for (; i + 12 <= 3 * n; i += 12)
    {
        __m128 p = _mm_sub_ps(_mm_loadu_ps(a + i), _mm_loadu_ps(b + i));         /* x0 y0 z0 x1 */
        __m128 q = _mm_sub_ps(_mm_loadu_ps(a + i + 4), _mm_loadu_ps(b + i + 4)); /* y1 z1 x2 y2 */
        __m128 r = _mm_sub_ps(_mm_loadu_ps(a + i + 8), _mm_loadu_ps(b + i + 8)); /* z2 x3 y3 z3 */
        p = _mm_mul_ps(p, p), q = _mm_mul_ps(q, q), r = _mm_mul_ps(r, r);
        const __m128 yz = _mm_shuffle_ps(p, q, _MM_SHUFFLE(1, 0, 2, 1)), xy = _mm_shuffle_ps(q, r, _MM_SHUFFLE(2, 1, 3, 2));
        const __m128 x = _mm_shuffle_ps(p, xy, _MM_SHUFFLE(2, 0, 3, 0)), y = _mm_shuffle_ps(yz, xy, _MM_SHUFFLE(3, 1, 2, 0));
        const __m128 z = _mm_shuffle_ps(yz, r, _MM_SHUFFLE(3, 0, 3, 1));
        m = _mm_max_ps(_mm_add_ps(_mm_add_ps(x, y), z), m);
    }
    float four[4];
    _mm_storeu_ps(four, m);
    for (int k = 0; k < 4; ++k)
        most = four[k] > most ? four[k] : most;
#endif
    for (; i < 3 * n; i += 3)
    {
        const float dx = a[i] - b[i], dy = a[i + 1] - b[i + 1], dz = a[i + 2] - b[i + 2];
        const float d2 = dx * dx + dy * dy + dz * dz;
        most = d2 > most ? d2 : most;
    }
    return most;
}

/* A frame's draws whose positions were kept (mo_draw), by kind, in the order they were drawn: each with four of its positions
 * (its first, last and two between), so a part's match (mo_nearest) reads these alone and not the frame's table */
#define MO_KINDS 4096u /* kinds of draw a frame (a power of two); past that, a part goes unmatched (the mask's) */
#define MO_NO_PART 0xFFFFFFFFu
typedef struct MoPart
{
    uint64_t claim; /* the frame a part took this one as where it was (mo_nearest): one part each */
    uint32_t e;     /* its entry in its frame's table (g_mo.e) */
    uint32_t n;     /* its positions' count */
    uint32_t next;  /* the next of its kind, MO_NO_PART at the last */
    float s[12];    /* its positions at 0, n / 3, 2 n / 3 and n - 1 */
} MoPart;
typedef struct MoKind
{
    uint64_t serial, kind; /* the frame it's of (not its table's: a slot free), and the kind */
    uint32_t head, tail;   /* its parts, first and last */
} MoKind;
static struct
{
    MoPart* part[2]; /* this frame's (part[g_mo.cur]) and the frame before's */
    uint32_t n[2], cap[2];
    uint64_t serial[2]; /* the frame each is of (g_mo.serial's then) */
    MoKind* kind[2];
} g_mop;

/* the kind's parts in frame t's (made in it, with make), or NULL */
static MoKind* mo_kind(int t, uint64_t kind, int make)
{
    MoKind* tab = g_mop.kind[t];
    const uint64_t serial = g_mo.serial[t];
    if (!tab || !serial || g_mop.serial[t] != serial)
        return NULL;
    uint32_t i = (uint32_t)(kind ^ kind >> 31) & (MO_KINDS - 1);
    for (int tries = 0; tries < 64; ++tries, i = (i + 1) & (MO_KINDS - 1))
    {
        MoKind* k = &tab[i];
        if (k->serial != serial)
        {
            if (!make)
                return NULL;
            k->serial = serial, k->kind = kind, k->head = k->tail = MO_NO_PART;
            return k;
        }
        if (k->kind == kind)
            return k;
    }
    return NULL;
}

/* this frame's draw of this kind, its n positions at pos kept and e its entry (mo_draw): noted for the next frame's mo_nearest */
static void mo_part_add(uint64_t kind, uint32_t n, const float* pos, const MoEntry* e)
{
    const int c = g_mo.cur;
    if (!g_mop.kind[c] && !(g_mop.kind[c] = (MoKind*)calloc(MO_KINDS, sizeof(MoKind))))
        return;
    if (g_mop.serial[c] != g_mo.serial[c])
        g_mop.serial[c] = g_mo.serial[c], g_mop.n[c] = 0; /* the frame's first */
    if (g_mop.n[c] == g_mop.cap[c])
    {
        const uint32_t cap = g_mop.cap[c] ? g_mop.cap[c] * 2 : 2048;
        MoPart* more = (MoPart*)realloc(g_mop.part[c], cap * sizeof(MoPart));
        if (!more)
            return;
        g_mop.part[c] = more, g_mop.cap[c] = cap;
    }
    MoKind* k = mo_kind(c, kind, 1);
    if (!k)
        return;
    const uint32_t at[4] = {0, n / 3, 2 * n / 3, n - 1}, i = g_mop.n[c]++;
    MoPart* p = &g_mop.part[c][i];
    p->claim = 0, p->e = (uint32_t)(e - g_mo.e[c]), p->n = n, p->next = MO_NO_PART;
    for (int j = 0; j < 4; ++j)
        memcpy(p->s + 3 * j, pos + 3 * at[j], 12);
    if (k->head == MO_NO_PART)
        k->head = i;
    else
        g_mop.part[c][k->tail].next = i;
    k->tail = i;
}

/* the frame before's draw of this kind (mo_draw's) with n positions that stood nearest pos's (its first, last and two between):
 * a character's part, found by where it is rather than by its place in the frame's order. Two in the same gear swap places in
 * that order as others come into view or leave it, and the one at a part's occurrence the frame before was then the other's;
 * two halves of one body alike in all but where they are share their first vertex's neighbourhood, not the rest.
 * A part new in view has no part the frame before: its nearest alike was a neighbour's in the same gear (two players in one
 * hat, a step apart), which gave it that one's place as where it had been - FSR fetched its history from there and showed
 * the other's hat through it. So none counts that any of its samples left by more than MO_CHAR_JUMP, or that another part took
 * already this frame; a part left without one is the Stability mask's (mo_draw). The first 256 of a kind are asked, in the
 * order they were drawn (the nearest of them; of two as near, the first) */
static const MoEntry* mo_nearest(uint64_t kind, uint32_t n, const float* pos)
{
    const int t = g_mo.cur ^ 1;
    const MoKind* k = mo_kind(t, kind, 0);
    if (!k)
        return NULL;
    const uint32_t at[4] = {0, n / 3, 2 * n / 3, n - 1};
    MoPart* best = NULL;
    float best_d2 = 0.0f;
    uint32_t i = k->head;
    for (int seen = 0; i != MO_NO_PART && seen < 256; ++seen, i = g_mop.part[t][i].next)
    {
        MoPart* p = &g_mop.part[t][i];
        if (p->n != n || p->claim == g_serial)
            continue;
        float d2 = 0.0f, far2 = 0.0f;
        for (int j = 0; j < 4; ++j)
        {
            const float *a = p->s + 3 * j, *b = pos + 3 * at[j];
            const float s = (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]);
            d2 += s;
            far2 = s > far2 ? s : far2;
        }
        if (far2 > MO_CHAR_JUMP * MO_CHAR_JUMP)
            continue;
        if (!best || d2 < best_d2)
            best = p, best_d2 = d2;
    }
    if (!best)
        return NULL;
    best->claim = g_serial;
    return &g_mo.e[t][best->e];
}
