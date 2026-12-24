// The rest of a far copy's twins (distance.cpp, find_twins). Ru'Aun Gardens' far copies (m_*) aren't cut up as the detailed pieces
// are: m_osid_cen_b is osid_cen_b_lf_h, osid_cen_b_rt_h and what stands between them, and m_osid_fl_f_c is twice as tall as
// osid_fl_f_c_h, so no box of theirs mostly is another's, both were drawn, and the plain slope of the one came through the steps
// of the other in stripes, all the way across the islands (2026-12-24). So, of the pieces no list holds together:
//   - a far copy and the pieces named as it is, whose boxes share half of the smaller's: m_osid_cen_b and osid_cen_b_lf_h
//     (pip_f1_n and pip_f1 too: _n is a far copy there);
//   - a far copy that has such a twin and any piece at least half in its box: osid_mask_fb1 in m_osid_fl_f_c, and the flights of
//     steps, which are pieces of their own (osid_stp*);
//   - and one with no twin by all this that's half in the boxes of several together: osid_cen_u in m_osid_cen_a and m_osid_cen_b.
// The steps are too small to be drawn past the lists (kFillMin) and made to be seen from 100 yalms, and where the far copy's left
// out for the detailed pieces round them there'd be a hole with the sky in it. So far_set_shown draws them whatever their size, and
// they go as far as the zone does: their distance of their own is taken off (kHasFar). Over the 17 lists of the zone's own file 2,088 pairs of surfaces lay on one another past the lists before this, and none after;
// no zone but Ru'Aun Gardens and Escha - Ru'Aun has a pair by it. An include unit of distance.cpp (inside its anonymous namespace).
constexpr float kCollisionFarSq = 1.0f; // a collision stand-in's own distance, squared: the game never draws it
constexpr float kFarSetIn = 0.5f, kFarSetPart = 0.2f; // of a piece's box: in one far copy's, and in each of several

// a piece's mesh's name, its level of detail's _h, _m or _l off
std::string piece_name(std::uintptr_t chunk)
{
    const auto* at = reinterpret_cast<const char*>(*reinterpret_cast<const std::uintptr_t*>(chunk + kChunkMesh) + kMeshName);
    std::string name(at, strnlen(at, 16));
    name.erase(name.find_last_not_of(' ') + 1);
    if (name.size() > 2 && name[name.size() - 2] == '_' && (name.back() == 'h' || name.back() == 'm' || name.back() == 'l'))
        name.resize(name.size() - 2);
    return name;
}

bool far_copy_name(const std::string& name)
{
    return name.size() > 2 && name.compare(0, 2, "m_") == 0;
}

// whether `far_name` is a far copy's and `name` a piece's it's the copy of: m_a_b's are a_b and a_b_c
bool copy_of(const std::string& far_name, const std::string& name)
{
    std::string base;
    if (far_copy_name(far_name))
        base = far_name.substr(2);
    else if (far_name.size() > 2 && far_name.compare(far_name.size() - 2, 2, "_n") == 0)
        base = far_name.substr(0, far_name.size() - 2);
    else
        return false;
    return name.compare(0, base.size(), base) == 0 && (name.size() == base.size() || name[base.size()] == '_');
}

// How much of box `b` is in `a`, both padded as overlap() pads them; `smaller`: of the smaller of the two instead
float share_in(const Box& b, const Box& a, bool smaller = false)
{
    float both = 1.0f, va = 1.0f, vb = 1.0f;
    for (int k = 0; k < 3; ++k) {
        const float lo = (std::max)(a.lo[k], b.lo[k]) - 0.25f, hi = (std::min)(a.hi[k], b.hi[k]) + 0.25f;
        if (hi <= lo)
            return 0.0f;
        both *= hi - lo;
        va *= a.hi[k] - a.lo[k] + 0.5f;
        vb *= b.hi[k] - b.lo[k] + 0.5f;
    }
    return both / (smaller ? (std::min)(va, vb) : vb);
}

// The far copies piece `b` is a part of, by the boxes (the second and third of the above), into `with`
template <class Apart>
void far_set_of(int b, const std::vector<int>& copies, const std::vector<Box>& boxes, bool twinless, const Apart& apart,
                std::vector<std::pair<int, int>>& with)
{
    std::vector<int> part;
    float together = 0.0f;
    bool in_one = false;
    for (const int a : copies) {
        const float share = share_in(boxes[b], boxes[a]);
        if (share < kFarSetPart || !apart(a, b))
            continue;
        if (share >= kFarSetIn) {
            with.emplace_back(a, b);
            in_one = true;
        } else {
            part.push_back(a);
            together += share;
        }
    }
    if (in_one || !twinless || together < kFarSetIn)
        return;
    for (const int a : part)
        with.emplace_back(a, b);
}

// Whether piece `i`, which the camera's list leaves out, stands in the place of a far copy that isn't drawn there
bool far_set_shown(const Twins& t, std::size_t i)
{
    if (t.set_copy.empty() || t.hidden[i] != 0)
        return false;
    for (int k = t.first[i]; k < t.first[i + 1]; ++k)
        if (t.set_copy[t.twins[k]] != 0 && t.hidden[t.twins[k]] != 0)
            return true;
    return false;
}

// Adds them to `found`, and the far copies of the first kind to t.set_copy; `pieces`: those in a list and with a mesh; `together(i, j)`: a list holds both. Returns how many pairs
template <class Together>
int find_far_sets(Twins& t, const std::vector<int>& pieces, const std::vector<Box>& boxes, const Together& together,
                  std::vector<std::vector<int>>& found)
{
    std::vector<std::string> names;
    std::vector<int> copies; // into pieces: what may be a far copy by its name
    for (const int i : pieces) {
        names.push_back(piece_name(t.chunks + static_cast<std::uintptr_t>(i) * kChunkSize));
        if (far_copy_name(names.back()) || (names.back().size() > 2 && names.back().compare(names.back().size() - 2, 2, "_n") == 0))
            copies.push_back(static_cast<int>(names.size()) - 1);
    }
    const auto apart = [&](int i, int j) {
        return std::find(found[i].begin(), found[i].end(), j) == found[i].end() && !together(i, j);
    };
    int pairs = 0;
    const auto pair = [&](int i, int j) {
        found[i].push_back(j);
        found[j].push_back(i);
        ++pairs;
    };
    std::vector<int> sets; // the far copies with a twin of their name
    for (const int c : copies) {
        const int i = pieces[c];
        bool named = false;
        for (std::size_t k = 0; k < pieces.size(); ++k) {
            const int j = pieces[k];
            if (i == j || !copy_of(names[c], names[k]) || share_in(boxes[i], boxes[j], true) < kFarSetIn || together(i, j))
                continue;
            named = true;
            if (apart(i, j))
                pair(i, j);
        }
        if (named && far_copy_name(names[c]))
            sets.push_back(i);
    }
    if (!sets.empty())
        t.set_copy.resize(t.count);
    for (const int a : sets)
        t.set_copy[a] = 1;
    std::vector<std::pair<int, int>> with;
    for (std::size_t k = 0; k < pieces.size() && !sets.empty(); ++k)
        if (const std::uintptr_t chunk = t.chunks + static_cast<std::uintptr_t>(pieces[k]) * kChunkSize;
            !far_copy_name(names[k]) && (*reinterpret_cast<const std::uint8_t*>(chunk + kHasFar) == 0 ||
                                         *reinterpret_cast<const float*>(chunk + kFarSq) > kCollisionFarSq))
            far_set_of(pieces[k], sets, boxes, found[pieces[k]].empty(), apart, with);
    for (const auto& [a, b] : with) {
        pair(a, b);
        *reinterpret_cast<std::uint8_t*>(t.chunks + static_cast<std::uintptr_t>(b) * kChunkSize + kHasFar) = 0;
    }
    return pairs;
}
