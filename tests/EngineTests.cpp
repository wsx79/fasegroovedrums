// Fase Groove Drums - Copyright (C) 2026 Fabio 'Pitch' Serra
// SPDX-License-Identifier: AGPL-3.0-or-later

// Engine tests (no JUCE): grooves, sections, random beats, fills and the note stream.

#include "GrooveEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>

using namespace fgd;

#include "TestSupport.h"


namespace
{
    int countHits (const std::string& line)
    {
        return (int) std::count_if (line.begin(), line.end(), isHit);
    }

    /** Every note-on is closed by a note-off, in time order, and no note is started twice. */
    bool wellFormed (const std::vector<NoteEvent>& events)
    {
        std::map<int, bool> on;
        double last = -1.0e9;
        for (const auto& e : events)
        {
            if (e.ppq < last - 1.0e-9)
                return false;
            last = e.ppq;
            if (e.isNoteOn())
            {
                if (on[e.note])
                    return false;
                on[e.note] = true;
            }
            else
                on[e.note] = false;
        }
        return std::none_of (on.begin(), on.end(), [] (const auto& p) { return p.second; });
    }

    /** A kick where it belongs: exactly on the beat or an 8th, or on an off 16th taking the swing
        (at most a dotted 16th late), never pushed or humanized. */
    bool kickOnGrid (double ppq)
    {
        const double steps = ppq / stepLength;
        if (std::abs (steps - std::round (steps)) < 1.0e-9)
            return true;
        const double below = std::floor (steps);
        return (long long) below % 2 != 0 && steps - below <= 0.5 + 1.0e-9;
    }

    int countOns (const std::vector<NoteEvent>& events, int note = -1)
    {
        return (int) std::count_if (events.begin(), events.end(),
                                    [note] (const NoteEvent& e) { return e.isNoteOn() && (note < 0 || e.note == note); });
    }

    DrumSettings straight()
    {
        DrumSettings s;
        s.swing = 0.0f;
        s.humanize = 0.0f;
        return s;
    }
}

static void testAccentGroove()
{
    // The hats sing on the offbeat and are softer on the 16ths; 0 = as written.
    auto s = straight();
    s.pattern = userPatternIndex();
    for (int i = 0; i < userPatternLength; ++i)
        s.user[(size_t) Lane::closedHat][(size_t) i] = 'x';
    std::map<int, int> byStep;
    for (const auto& e : GrooveEngine::renderClip (s, 4.0))
        if (e.isNoteOn())
            byStep[(int) std::lround (e.ppq / stepLength) % 4] = e.velocity;
    CHECK (byStep[2] > byStep[0] && byStep[0] > byStep[3] && byStep[3] > byStep[1]);

    s.accentGroove = 0.0f;
    std::set<int> flat;
    for (const auto& e : GrooveEngine::renderClip (s, 4.0))
        if (e.isNoteOn())
            flat.insert (e.velocity);
    CHECK (flat.size() == 1);
}

static void testPresets()
{
    const auto& presets = drumPatterns();
    CHECK (presets.size() == 79);   // as the README and the guide say: change them together

    std::set<std::string> names;
    std::set<std::string> categories;
    for (const auto& p : presets)
    {
        CHECK (p.length() == 16 || p.length() == 32);
        for (const auto& line : p.lanes)
        {
            CHECK ((int) line.size() == p.length());
            CHECK (std::all_of (line.begin(), line.end(), [] (char c) { return c == '.' || isHit (c); }));
        }
        CHECK (categoryIndex (p.category) >= 0);
        CHECK (names.insert (p.name).second);   // no two grooves with the same name
        categories.insert (p.category);
    }

    // Every genre of Fase Groove Piano has drums.
    CHECK (grooveCategories().size() == 14);   // the 13 of Fase Groove Piano and Latin House
    CHECK (categories.size() == grooveCategories().size());
    CHECK (userPatternIndex() == randomPatternIndex() + 1);
}

static void testLanes()
{
    for (int l = 0; l < numLanes; ++l)
    {
        CHECK (laneForGeneralMidiNote (defaultNote (l)) == l);
        CHECK (std::string (generalMidiDrumName (defaultNote (l))).size() > 0);
    }
    CHECK (laneForGeneralMidiNote (35) == (int) Lane::kick);
    CHECK (laneForGeneralMidiNote (100) == -1);
}

static void testRenderBasics()
{
    auto s = straight();
    s.pattern = 0;   // Piano House Classic: four on the floor

    const auto events = GrooveEngine::renderClip (s, 16.0);   // 4 bars
    CHECK (wellFormed (events));
    CHECK (countOns (events, 36) == 16);   // a kick on every beat

    // The kick lands exactly on the beat with no swing and no humanize.
    for (const auto& e : events)
        if (e.isNoteOn() && e.note == 36)
            CHECK (std::abs (e.ppq - std::round (e.ppq)) < 1.0e-9);

    // Rendering in small blocks gives the same notes as one big block.
    GrooveEngine engine;
    std::vector<NoteEvent> blocks;
    for (double t = 0.0; t < 16.0; t += 0.0937)
        engine.render (t, std::min (16.0, t + 0.0937), s, blocks);
    engine.allNotesOff (16.0, blocks);
    CHECK (wellFormed (blocks));
    CHECK (countOns (blocks) == countOns (events));
}

static void testSwingAndHumanize()
{
    auto s = straight();
    s.pattern = 0;
    s.accentGroove = 0.0f;
    s.swing = 1.0f;
    const auto events = GrooveEngine::renderClip (s, 4.0);

    // Odd 16ths are pushed a third of a 16th later; the beats stay put.
    bool sawOdd = false;
    for (const auto& e : events)
        if (e.isNoteOn())
        {
            const double steps = e.ppq / stepLength;
            const double frac = steps - std::floor (steps + 1.0e-9);
            CHECK (frac < 1.0e-6 || std::abs (frac - 1.0 / 3.0) < 1.0e-6);
            sawOdd = sawOdd || std::abs (frac - 1.0 / 3.0) < 1.0e-6;
        }
    CHECK (sawOdd);

    // Same settings, same feel; NEW FEEL changes it.
    auto h = straight();
    h.humanize = 1.0f;
    const auto a = GrooveEngine::renderClip (h, 8.0);
    const auto b = GrooveEngine::renderClip (h, 8.0);
    CHECK (a.size() == b.size());
    bool same = true;
    for (size_t i = 0; i < a.size() && i < b.size(); ++i)
        same = same && a[i].ppq == b[i].ppq && a[i].velocity == b[i].velocity;
    CHECK (same);

    h.humanizeSeed = 12345;
    const auto c = GrooveEngine::renderClip (h, 8.0);
    bool differs = false;
    for (size_t i = 0; i < a.size() && i < c.size(); ++i)
        differs = differs || a[i].ppq != c[i].ppq || a[i].velocity != c[i].velocity;
    CHECK (differs);
}

static void testMuteMappingAndLevels()
{
    auto s = straight();
    s.pattern = 0;
    s.muted[(size_t) Lane::kick] = true;
    CHECK (countOns (GrooveEngine::renderClip (s, 8.0), 36) == 0);

    s.muted[(size_t) Lane::kick] = false;
    s.notes[(size_t) Lane::kick] = 24;   // remapped
    const auto events = GrooveEngine::renderClip (s, 8.0);
    CHECK (countOns (events, 36) == 0);
    CHECK (countOns (events, 24) == 8);

    s.levels[(size_t) Lane::kick] = 0.5f;
    for (const auto& e : GrooveEngine::renderClip (s, 4.0))
        if (e.isNoteOn() && e.note == 24)
            CHECK (e.velocity <= 64);
}

static void testSections()
{
    const auto& base = drumPatterns()[0];

    const auto intro = applySection (base, Section::intro);
    CHECK (countHits (intro[Lane::kick]) > 0);
    CHECK (countHits (intro[Lane::clap]) == 0);
    CHECK (intro.length() == base.length());

    const auto br = applySection (base, Section::breakdown);
    CHECK (countHits (br[Lane::kick]) == 0);
    CHECK (countHits (br[Lane::clap]) == 0);

    const auto build = applySection (base, Section::buildup);
    CHECK (countHits (build[Lane::snare]) > countHits (base[Lane::snare]));

    // The drop: a crash on its first bar, then every 8 bars.
    auto s = straight();
    s.pattern = 2;   // Piano Pumper (no crash written)
    s.section = Section::drop;
    const auto drop = GrooveEngine::renderClip (s, 64.0);
    CHECK (countOns (drop, 49) == 2);
}

static void testRandomBeats()
{
    for (int genre = 0; genre < (int) grooveCategories().size(); ++genre)
        for (std::uint32_t seed = 1; seed < 40; ++seed)
        {
            const auto p = makeRandomPattern (seed, (float) (seed % 5) / 4.0f, genre);
            CHECK (p.length() == randomBeatLength);
            CHECK (countHits (p[Lane::kick]) > 0);
            CHECK (countHits (p[Lane::snare]) + countHits (p[Lane::clap]) + countHits (p[Lane::rim]) > 0);
            CHECK (p.category == grooveCategories()[(size_t) genre]);
        }

    // Same seed = same beat; another seed = another beat (most of the time).
    const auto a = makeRandomPattern (7, 0.5f, 0), b = makeRandomPattern (7, 0.5f, 0);
    CHECK (a.lanes == b.lanes);
    int different = 0;
    for (std::uint32_t seed = 1; seed < 20; ++seed)
        if (makeRandomPattern (seed, 0.5f, 1).lanes != makeRandomPattern (seed + 100, 0.5f, 1).lanes)
            ++different;
    CHECK (different > 10);

    // More density, more notes (on average).
    int sparse = 0, busy = 0;
    for (std::uint32_t seed = 1; seed < 50; ++seed)
    {
        for (const auto& l : makeRandomPattern (seed, 0.0f, 1).lanes) sparse += countHits (l);
        for (const auto& l : makeRandomPattern (seed, 1.0f, 1).lanes) busy += countHits (l);
    }
    CHECK (busy > sparse);

    // The random beat plays through the engine.
    auto s = straight();
    s.pattern = randomPatternIndex();
    s.randomGenre = 6;
    CHECK (wellFormed (GrooveEngine::renderClip (s, 16.0)));
}

static void testFillsAndVariations()
{
    auto s = straight();
    s.pattern = 2;   // Piano Pumper: no snare, no toms
    s.fillEveryBars = 4;

    for (int style = 0; style < numFillStyles; ++style)
    {
        s.fillStyle = (FillStyle) style;
        const auto events = GrooveEngine::renderClip (s, 32.0);
        CHECK (wellFormed (events));
        // A crash on the bar after each fill: bar 5, and bar 1 (the loop comes round from a fill).
        CHECK (countOns (events, 49) == 2);
    }

    s.fillStyle = FillStyle::snareRoll;
    const auto roll = GrooveEngine::renderClip (s, 16.0);
    CHECK (countOns (roll, 38) == 10);   // 8ths, then 32nds over the last beat of bar 4

    s.fillStyle = FillStyle::tomRun;
    std::set<int> toms;
    for (const auto& e : GrooveEngine::renderClip (s, 16.0))
        if (e.isNoteOn() && e.lane == (int) Lane::tom)
            toms.insert (e.note);
    CHECK (toms.size() == 4);   // four different toms

    s.crashAfterFill = false;
    CHECK (countOns (GrooveEngine::renderClip (s, 32.0), 49) == 0);

    // Fills only in the main part and the drop.
    s.crashAfterFill = true;
    s.section = Section::intro;
    CHECK (countOns (GrooveEngine::renderClip (s, 32.0), 49) == 0);

    // Variation: the turnaround bar differs from the groove.
    const auto& base = drumPatterns()[0];
    int changed = 0;
    for (std::uint32_t seed = 1; seed < 30; ++seed)
        if (makeVariation (base, seed).lanes != base.lanes)
            ++changed;
    CHECK (changed == 29);

    auto v = straight();
    v.variationEvery = 4;
    CHECK (GrooveEngine::loopLengthInSteps (v) == 64);
    CHECK (wellFormed (GrooveEngine::renderClip (v, 32.0)));
}

static void testUserPatternAndFlams()
{
    auto s = straight();
    s.pattern = userPatternIndex();
    for (auto& lane : s.user)
        lane.fill ('.');
    s.user[(size_t) Lane::snare][4] = 'f';
    s.user[(size_t) Lane::kick][0] = 'X';

    const auto events = GrooveEngine::renderClip (s, 8.0);
    CHECK (wellFormed (events));
    CHECK (countOns (events, 36) == 1);
    CHECK (countOns (events, 38) == 2);   // the flam: grace note + hit

    double grace = -1.0, hit = -1.0;
    int graceVel = 0, hitVel = 0;
    for (const auto& e : events)
        if (e.isNoteOn() && e.note == 38)
        {
            if (grace < 0.0) { grace = e.ppq; graceVel = e.velocity; }
            else             { hit = e.ppq; hitVel = e.velocity; }
        }
    CHECK (grace < hit && hit - grace < 0.05);
    CHECK (graceVel < hitVel);
}

static void testArrangement()
{
    auto s = straight();
    s.pattern = 0;
    std::vector<GrooveEngine::Marker> markers;
    const auto events = GrooveEngine::renderArrangement (s, defaultArrangement(), &markers);
    CHECK (wellFormed (events));
    CHECK (markers.size() == defaultArrangement().size());
    CHECK (markers.front().name == "Intro");
    CHECK (std::abs (markers[1].ppq - 32.0) < 1.0e-9);   // after the 8-bar intro

    // No kick in the break (bars 24..31 of the song).
    for (const auto& e : events)
        if (e.isNoteOn() && e.note == 36)
            CHECK (e.ppq < 24 * 4.0 || e.ppq >= 32 * 4.0);

    // The drop starts with a crash.
    const double dropStart = (8 + 16 + 8 + 4) * 4.0;
    CHECK (std::any_of (events.begin(), events.end(),
                        [dropStart] (const NoteEvent& e) { return e.isNoteOn() && e.note == 49 && std::abs (e.ppq - dropStart) < 1.0e-6; }));
    CHECK (events.back().ppq <= 60 * 4.0 + 1.0e-9);
}

static void testPartsSectionsAndLanes()
{
    // A-D order: A A B C repeats the first half bar.
    auto base = drumPatterns()[0];
    normalisePattern (base, randomBeatLength);
    const auto ordered = applySegmentOrder (base, { 0, 0, 1, 2 });
    for (int l = 0; l < numLanes; ++l)
        CHECK (ordered.lanes[(size_t) l].substr (8, 8) == base.lanes[(size_t) l].substr (0, 8));

    // A section's own version keeps the kick and is repeatable.
    const auto a = makeSectionVariation (base, 5), b = makeSectionVariation (base, 5);
    CHECK (a.lanes == b.lanes);
    CHECK (a.lanes != base.lanes);
    CHECK (countHits (a[Lane::kick]) >= countHits (base[Lane::kick]));

    // A single drum: never empty, the right length, repeatable.
    for (int genre = 0; genre < (int) grooveCategories().size(); ++genre)
        for (int l = 0; l < numLanes; ++l)
        {
            const auto line = makeRandomLane ((Lane) l, 3, 0.5f, genre);
            CHECK ((int) line.size() == randomBeatLength);
            CHECK (countHits (line) > 0);
            CHECK (line == makeRandomLane ((Lane) l, 3, 0.5f, genre));
        }

    // Velocity set by hand on a step of the user pattern.
    auto s = straight();
    s.pattern = userPatternIndex();
    s.user[(size_t) Lane::kick][0] = 'x';
    s.userVelocity[(size_t) Lane::kick][0] = 50;
    for (const auto& e : GrooveEngine::renderClip (s, 4.0))
        if (e.isNoteOn())
            CHECK (e.velocity == 50);

    // ...and it stays on the variation bar and under a fill (the kick keeps the floor).
    s.variationEvery = 4;
    s.fillEveryBars = 4;
    for (int i = 0; i < userPatternLength; i += 4)
    {
        s.user[(size_t) Lane::kick][(size_t) i] = 'x';
        s.userVelocity[(size_t) Lane::kick][(size_t) i] = 50;
    }
    for (const auto& e : GrooveEngine::renderClip (s, 16.0))
        if (e.isNoteOn() && e.lane == (int) Lane::kick)
            if (std::abs (e.ppq - std::round (e.ppq)) < 1.0e-6)   // the hand-set kicks (a variation may add a pick-up)
                CHECK (e.velocity == 50);

    // A section's own fill: only on its last bar, or none.
    std::vector<ArrangementPart> parts { { Section::main, 4, 0, (int) FillStyle::tomRun } };
    auto f = straight();
    f.pattern = 2;
    f.fillEveryBars = 1;
    int toms = 0;
    for (const auto& e : GrooveEngine::renderArrangement (f, parts))
        if (e.isNoteOn() && e.lane == (int) Lane::tom)
        {
            ++toms;
            CHECK (e.ppq >= 12.0);
        }
    CHECK (toms == 4);
    parts[0].endFill = -2;
    for (const auto& e : GrooveEngine::renderArrangement (f, parts))
        CHECK (! (e.isNoteOn() && (e.lane == (int) Lane::crash || e.lane == (int) Lane::snare)));
}

static void testKickAlwaysOnTheGrid()
{
    // Whatever the swing, humanize, feel, groove or random beat: every kick exactly on a 16th.
    for (int pattern = 0; pattern <= randomPatternIndex(); ++pattern)
    {
        DrumSettings s;
        s.pattern = pattern;
        s.swing = 1.0f;
        s.humanize = 1.0f;
        s.humanizeSeed = 777;
        s.fillEveryBars = 2;
        s.variationEvery = 4;
        s.randomGenre = pattern % 13;
        for (const auto& e : GrooveEngine::renderClip (s, 32.0))
            if (e.isNoteOn() && e.lane == (int) Lane::kick)
                CHECK (kickOnGrid (e.ppq));
    }

    // A flam on the kick has no grace note.
    auto s = straight();
    s.pattern = userPatternIndex();
    s.user[(size_t) Lane::kick][3] = 'f';
    CHECK (countOns (GrooveEngine::renderClip (s, 8.0), 36) == 1);
}

static void testFourBarGrooves()
{
    // Parts of one bar: every groove plays four bars, the parts A-D are bars 1-4.
    auto s = straight();
    s.grooveBars = 4;
    CHECK (GrooveEngine::patternLength (s) == 64);
    CHECK (GrooveEngine::basePattern (s).length() == 64);
    s.segmentOrder = { 0, 0, 0, 1 };
    const auto p = GrooveEngine::resolvePattern (s);
    for (int l = 0; l < numLanes; ++l)
        CHECK (p.lanes[(size_t) l].substr (32, 16) == p.lanes[(size_t) l].substr (0, 16));

    // The random beat: bars 1-2 again, then a turnaround.
    s.pattern = randomPatternIndex();
    s.segmentOrder = { 0, 1, 2, 3 };
    const auto r = GrooveEngine::basePattern (s);
    CHECK (r.length() == 64);
    CHECK (r[Lane::kick].substr (32, 16) == r[Lane::kick].substr (0, 16));

    // The user pattern uses all four bars.
    s.pattern = userPatternIndex();
    s.user[(size_t) Lane::clap][50] = 'X';
    const auto events = GrooveEngine::renderClip (s, 16.0);
    CHECK (countOns (events, 39) == 1);
    CHECK (GrooveEngine::loopLengthInSteps (s) == 64);
}

static void testJackinGroove()
{
    const int jackin = categoryIndex ("Jackin'");
    CHECK (jackin >= 0);
    CHECK (genreSwing (jackin) >= 0.7f && genreSwing (jackin) <= 1.0f);

    // Random jackin beats: four on the floor, the clap on 2 and 4, a hat on every offbeat.
    for (std::uint32_t seed = 1; seed < 60; ++seed)
    {
        const auto p = makeRandomPattern (seed, (float) (seed % 5) / 4.0f, jackin);
        for (int i = 0; i < 32; ++i)
        {
            if (i < 29)
                CHECK (isHit (p[Lane::kick][(size_t) i]) == (i % 4 == 0));
            if (i % 4 == 2 && i != 14 && i != 30)   // (an open hat accent can take the last offbeat)
                CHECK (isHit (p[Lane::closedHat][(size_t) i]) || isHit (p[Lane::openHat][(size_t) i]));
        }
        CHECK (isHit (p[Lane::clap][4]) && isHit (p[Lane::clap][12]));
    }

    // The jackin grooves keep the clap on 2 and 4.
    for (const auto& g : drumPatterns())
        if (g.category == "Jackin'")
        {
            CHECK (isHit (g[Lane::clap][4]) && isHit (g[Lane::clap][12]));
        }

    // Most of them have the 909 snare under the clap, and the random ones often do.
    int withSnare = 0, jackinGrooves = 0, randomWithSnare = 0;
    for (const auto& g : drumPatterns())
        if (g.category == "Jackin'")
        {
            ++jackinGrooves;
            withSnare += std::any_of (g[Lane::snare].begin(), g[Lane::snare].end(), isHit) ? 1 : 0;
        }
    CHECK (withSnare * 2 > jackinGrooves);
    for (std::uint32_t seed = 1; seed < 60; ++seed)
    {
        const auto p = makeRandomPattern (seed, 0.6f, jackin);
        randomWithSnare += std::any_of (p[Lane::snare].begin(), p[Lane::snare].end(), isHit) ? 1 : 0;
    }
    CHECK (randomWithSnare > 25);

    // The clap lands a hair before the snare under it; the kick stays on the grid.
    int index = -1;
    for (size_t i = 0; i < drumPatterns().size(); ++i)
        if (drumPatterns()[i].name == "Jack Hybrid")
            index = (int) i;
    CHECK (index >= 0);
    auto s = straight();
    s.pattern = index;
    double clapAt = -1.0, snareAt = -1.0;
    for (const auto& e : GrooveEngine::renderClip (s, 4.0))
        if (e.isNoteOn() && e.ppq > 0.9 && e.ppq < 1.1)
        {
            if (e.lane == (int) Lane::clap) clapAt = e.ppq;
            if (e.lane == (int) Lane::snare) snareAt = e.ppq;
            if (e.lane == (int) Lane::kick) CHECK (std::abs (e.ppq - 1.0) < 1.0e-9);
        }
    CHECK (clapAt > 0.0 && snareAt > 0.0 && clapAt < snareAt);
}

static void testGenresHaveDistinctGrooves()
{
    // Within every genre the grooves are different beats, not copies with one hit changed.
    auto at = [] (const DrumPattern& g, int lane, int i)
    {
        const auto& line = g.lanes[(size_t) lane];
        return line.empty() ? '.' : line[(size_t) i % line.size()];
    };
    for (const auto& category : grooveCategories())
    {
        std::vector<const DrumPattern*> grooves;
        for (const auto& g : drumPatterns())
            if (g.category == category)
                grooves.push_back (&g);
        CHECK (grooves.size() >= 4);
        for (size_t a = 0; a < grooves.size(); ++a)
            for (size_t b = a + 1; b < grooves.size(); ++b)
            {
                int different = 0;
                for (int l = 0; l < numLanes; ++l)
                    for (int i = 0; i < 32; ++i)
                        different += isHit (at (*grooves[a], l, i)) != isHit (at (*grooves[b], l, i)) ? 1 : 0;
                if (different < 10)
                    std::printf ("  too alike in %s: %s / %s (%d)\n", category, grooves[a]->name.c_str(), grooves[b]->name.c_str(), different);
                CHECK (different >= 10);
            }
    }
}

static void testJackinCharacter()
{
    std::vector<const DrumPattern*> jack;
    for (const auto& g : drumPatterns())
        if (g.category == "Jackin'")
            jack.push_back (&g);
    CHECK (jack.size() >= 10);

    auto at = [] (const DrumPattern& g, int lane, int i)   // the groove's step, its line repeated to 32
    {
        const auto& line = g.lanes[(size_t) lane];
        return line.empty() ? '.' : line[(size_t) i % line.size()];
    };

    // No two jackin grooves are (almost) the same beat.
    for (size_t a = 0; a < jack.size(); ++a)
        for (size_t b = a + 1; b < jack.size(); ++b)
        {
            int different = 0;
            for (int l = 0; l < numLanes; ++l)
                for (int i = 0; i < 32; ++i)
                    different += isHit (at (*jack[a], l, i)) != isHit (at (*jack[b], l, i)) ? 1 : 0;
            CHECK (different >= 6);
        }

    // Their hats aren't all the same offbeat line, ghosts and accents are part of them, and
    // some kicks have a ghost or a pick-up (always on the grid).
    std::set<std::string> hatLines;
    int withGhosts = 0, kickVariations = 0;
    for (const auto* g : jack)
    {
        std::string hats;
        bool ghost = false;
        for (int i = 0; i < 32; ++i)
        {
            hats += at (*g, (int) Lane::closedHat, i);
            for (int l = 0; l < numLanes; ++l)
                ghost = ghost || at (*g, l, i) == 'g';
        }
        hatLines.insert (hats);
        withGhosts += ghost ? 1 : 0;
        bool variation = false;
        for (int i = 0; i < 32; ++i)
            variation = variation || (isHit (at (*g, (int) Lane::kick, i)) && i % 4 != 0);
        kickVariations += variation ? 1 : 0;
    }
    CHECK ((int) hatLines.size() * 3 >= (int) jack.size() * 2);
    CHECK (withGhosts * 3 >= (int) jack.size() * 2);
    CHECK (kickVariations >= 4 && kickVariations * 2 < (int) jack.size());   // most stay straight and strong

    // The same seed, the same random beat.
    const int jackin = categoryIndex ("Jackin'");
    for (std::uint32_t seed = 1; seed < 20; ++seed)
        CHECK (makeRandomPattern (seed, 0.5f, jackin).lanes == makeRandomPattern (seed, 0.5f, jackin).lanes);

    // Played with swing, humanize and fills: the MIDI is in order and every note ends.
    for (size_t i = 0; i < drumPatterns().size(); ++i)
        if (drumPatterns()[i].category == "Jackin'")
        {
            DrumSettings s;
            s.pattern = (int) i;
            s.swing = genreSwing (jackin);
            s.humanize = 0.3f;
            s.fillEveryBars = 4;
            const auto events = GrooveEngine::renderClip (s, 64.0);
            std::array<int, 128> open {};
            double last = 0.0;
            for (const auto& e : events)
            {
                CHECK (e.ppq >= last - 1.0e-9);
                last = e.ppq;
                open[(size_t) e.note] += e.isNoteOn() ? 1 : -1;
                CHECK (open[(size_t) e.note] >= 0 && open[(size_t) e.note] <= 1);
                if (e.lane == (int) Lane::kick && e.isNoteOn())
                    CHECK (kickOnGrid (e.ppq));   // the kick on the grid (an off 16th swings)
            }
            for (int n : open)
                CHECK (n == 0);
        }
}

static void testHatsOnTheSameStep()
{
    // Closed and open hat on the same step: only the open hat plays (it would be choked).
    auto s = straight();
    s.pattern = userPatternIndex();
    for (int i = 0; i < userPatternLength; ++i)
    {
        s.user[(size_t) Lane::closedHat][(size_t) i] = 'x';
        s.user[(size_t) Lane::openHat][(size_t) i] = i % 4 == 2 ? 'x' : '.';
    }
    int open = 0, closedWithOpen = 0;
    for (const auto& e : GrooveEngine::renderClip (s, 4.0))
        if (e.isNoteOn())
        {
            const int step = (int) std::lround (e.ppq * 4.0) % 4;
            open += e.lane == (int) Lane::openHat ? 1 : 0;
            closedWithOpen += e.lane == (int) Lane::closedHat && step == 2 ? 1 : 0;
        }
    CHECK (open == 4);   // one bar
    CHECK (closedWithOpen == 0);
}

static void testDrumFeel()
{
    auto onsets = [] (const std::vector<NoteEvent>& events, int note)
    {
        std::vector<double> t;
        for (const auto& e : events)
            if (e.isNoteOn() && e.note == note)
                t.push_back (e.ppq);
        return t;
    };

    // A clap pushed 20 ms ahead at 120 BPM lands 0.04 beats early; the kick never moves.
    auto s = straight();
    s.pattern = userPatternIndex();
    s.user[(size_t) Lane::kick][0] = s.user[(size_t) Lane::kick][4] = 'X';
    s.user[(size_t) Lane::clap][4] = 'X';
    s.user[(size_t) Lane::closedHat][1] = 'x';
    s.tempo = 120.0;
    s.laneShift[(size_t) Lane::clap] = -20.0f;
    s.laneShift[(size_t) Lane::kick] = 30.0f;
    auto e = GrooveEngine::renderClip (s, 4.0);
    CHECK (std::abs (onsets (e, 39)[0] - (1.0 - 0.04)) < 1.0e-9);
    CHECK (std::abs (onsets (e, 36)[1] - 1.0) < 1.0e-9);

    // The heaviest swing: a dotted 16th (half a step late). A drum can take none of it.
    s.swing = 1.5f;
    e = GrooveEngine::renderClip (s, 4.0);
    CHECK (std::abs (onsets (e, 42)[0] - 1.5 * stepLength) < 1.0e-9);
    s.laneSwing[(size_t) Lane::closedHat] = 0.0f;
    e = GrooveEngine::renderClip (s, 4.0);
    CHECK (std::abs (onsets (e, 42)[0] - stepLength) < 1.0e-9);

    // A groove template: its timing and levels instead of the swing.
    s.laneSwing[(size_t) Lane::closedHat] = 1.0f;
    s.grooveTemplate.active = true;
    s.grooveTemplate.timing[1] = 0.25f;
    s.grooveTemplate.level[1] = 0.5f;
    e = GrooveEngine::renderClip (s, 4.0);
    CHECK (std::abs (onsets (e, 42)[0] - 1.25 * stepLength) < 1.0e-9);
    CHECK (std::abs (onsets (e, 36)[0]) < 1.0e-9);
    s.grooveTemplate.active = false;
    s.accentGroove = 0.0f;   // compare with the hat as written
    const int loud = [&] { for (const auto& n : GrooveEngine::renderClip (s, 4.0)) if (n.isNoteOn() && n.note == 42) return n.velocity; return 0; }();
    s.grooveTemplate.active = true;
    const int soft = [&] { for (const auto& n : GrooveEngine::renderClip (s, 4.0)) if (n.isNoteOn() && n.note == 42) return n.velocity; return 0; }();
    CHECK (soft < loud);
    s.grooveTemplate.active = false;

    // A roll of three on a hat; never on the kick.
    s.userRoll[(size_t) Lane::closedHat][1] = 3;
    s.userRoll[(size_t) Lane::kick][0] = 4;
    e = GrooveEngine::renderClip (s, 4.0);
    CHECK (countOns (e, 42) == 3);
    CHECK (countOns (e, 36) == 2);
    CHECK (wellFormed (e));

    // A step with a 50% chance plays about half the time, the same way every time.
    auto c = straight();
    c.pattern = userPatternIndex();
    for (int i = 0; i < 32; ++i)
    {
        c.user[(size_t) Lane::closedHat][(size_t) i] = 'x';
        c.userChance[(size_t) Lane::closedHat][(size_t) i] = 50;
    }
    const int played = countOns (GrooveEngine::renderClip (c, 64.0), 42);
    CHECK (played > 80 && played < 176);
    CHECK (played == countOns (GrooveEngine::renderClip (c, 64.0), 42));
}

static void testNewFills()
{
    // Every fill style plays something, and the kick stays on the grid.
    for (int style = 0; style < numFillStyles; ++style)
    {
        auto s = straight();
        s.pattern = 0;
        s.fillEveryBars = 1;
        s.fillStyle = (FillStyle) style;
        s.customFill[(size_t) Lane::tom][12] = 'X';
        s.customFill[(size_t) Lane::tom][14] = 'x';
        const auto e = GrooveEngine::renderClip (s, 4.0);
        CHECK (wellFormed (e));
        for (const auto& n : e)
            if (n.isNoteOn() && n.lane == (int) Lane::kick)
                CHECK (std::abs (n.ppq / stepLength - std::round (n.ppq / stepLength)) < 1.0e-9);
    }

    // The custom fill: the toms drawn, the drums it doesn't use keep the groove.
    auto s = straight();
    s.pattern = 0;
    s.fillEveryBars = 1;
    s.fillStyle = FillStyle::custom;
    s.customFill[(size_t) Lane::tom][12] = 'X';
    s.customFill[(size_t) Lane::tom][14] = 'x';
    auto e = GrooveEngine::renderClip (s, 4.0);
    CHECK (countOns (e, 45) == 2);
    CHECK (countOns (e, 36) == 4);

    // Kick build: 16th kicks on the last beat.
    s.fillStyle = FillStyle::kickBuild;
    e = GrooveEngine::renderClip (s, 4.0);
    CHECK (countOns (e, 36) == 7);
}

static void testEarlyTemplateHitsAcrossBlocks()
{
    DrumSettings s;
    s.pattern = userPatternIndex();
    for (auto& row : s.user) row.fill ('.');
    const auto lane = (size_t) Lane::snare;
    for (int step = 3; step < 32; step += 4) s.user[lane][(size_t) step] = 'f';
    s.tempo = 400.0;
    s.humanize = 0.0f;
    s.fillEveryBars = 0;
    s.variationEvery = 0;
    s.laneShift[lane] = -40.0f;
    s.laneSwing[lane] = 2.0f;
    s.grooveTemplate.active = true;
    s.grooveTemplate.timing.fill (-0.5f);
    s.grooveTemplate.level.fill (1.0f);
    std::vector<NoteEvent> whole;   // one block (a clip would leave out the next time round's early hits)
    {
        GrooveEngine once;
        once.render (0.0, 16.0, s, whole);
        once.allNotesOff (16.0, whole);
    }
    GrooveEngine engine;
    std::vector<NoteEvent> small;
    for (double t = 0.0; t < 16.0; t += 0.019)
        engine.render (t, std::min (t + 0.019, 16.0), s, small);
    engine.allNotesOff (16.0, small);
    CHECK (whole.size() == small.size());
    for (size_t i = 0; i < std::min (whole.size(), small.size()); ++i)
        CHECK (whole[i].note == small[i].note && whole[i].velocity == small[i].velocity
               && std::abs (whole[i].ppq - small[i].ppq) < 1.0e-8);
}

static void testSongPhrasesAndSeams()
{
    auto onsAt = [] (const std::vector<NoteEvent>& e, int note, double from, double to)
    {
        return (int) std::count_if (e.begin(), e.end(), [=] (const NoteEvent& n) { return n.isNoteOn() && n.note == note && n.ppq >= from && n.ppq < to; });
    };

    // Fills count from the section's start: after a 6-bar intro, an 8-bar main part fills on its own last bar.
    auto s = straight();
    s.pattern = 2;   // no toms of its own
    s.fillEveryBars = 8;
    s.fillStyle = FillStyle::tomRun;
    const auto song = GrooveEngine::renderArrangement (s, { { Section::intro, 6 }, { Section::main, 8 } });
    CHECK (wellFormed (song));
    int toms = 0;
    for (const auto& e : song)
        if (e.isNoteOn() && e.lane == (int) Lane::tom)
        {
            ++toms;
            CHECK (e.ppq >= 13 * 4.0 && e.ppq < 14 * 4.0);
        }
    CHECK (toms == 4);

    // A section's own fill brings a crash on the next one, whatever the Fills setting.
    s.fillEveryBars = 0;
    auto withFill = GrooveEngine::renderArrangement (s, { { Section::intro, 4, 0, (int) FillStyle::snareRoll }, { Section::buildup, 4 } });
    CHECK (onsAt (withFill, 49, 16.0 - 1.0e-9, 16.0 + 1.0e-6) == 1);
    withFill = GrooveEngine::renderArrangement (s, { { Section::intro, 4, 0, -2 }, { Section::buildup, 4 } });
    CHECK (onsAt (withFill, 49, 0.0, 32.0) == 0);

    // The build-up rises over the whole section: no restart after two bars, louder at the end,
    // and the kick stops for its last two beats.
    s.pattern = 0;
    const auto build = GrooveEngine::renderArrangement (s, { { Section::buildup, 4 } });
    CHECK (onsAt (build, 38, 8.0, 12.0) > onsAt (build, 38, 0.0, 4.0));
    CHECK (onsAt (build, 38, 12.0, 16.0) >= onsAt (build, 38, 8.0, 12.0));
    int first = 0, last = 0;
    for (const auto& e : build)
        if (e.isNoteOn() && e.note == 38)
            (e.ppq < 4.0 ? first : last) = std::max (e.ppq < 4.0 ? first : last, e.velocity);
    CHECK (first < last);
    CHECK (onsAt (build, 36, 14.0, 16.0) == 0);

    // A hat pushed ahead: a clip doesn't play the next time round's first hat at its end...
    auto p = straight();
    p.pattern = 0;
    p.laneShift[(size_t) Lane::closedHat] = -6.0f;
    const auto clip = GrooveEngine::renderClip (p, 8.0);
    CHECK (onsAt (clip, 42, 7.9, 8.0) == 0);
    CHECK (onsAt (clip, 42, 0.0, 1.0e-9) == 1);
    // ...and in a song the next part's first hat keeps its length.
    const auto parts = GrooveEngine::renderArrangement (p, { { Section::main, 2 }, { Section::main, 2 } });
    bool early = false;
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i].isNoteOn() && parts[i].note == 42 && parts[i].ppq > 7.9 && parts[i].ppq < 8.0)
            for (size_t j = i + 1; j < parts.size(); ++j)
                if (parts[j].note == 42)
                {
                    early = ! parts[j].isNoteOn() && parts[j].ppq > 8.1;
                    break;
                }
    CHECK (early);
}

static void testMidiChokeMapsAndBassSpace()
{
    // The closed hat closes the open hat in MIDI too.
    auto s = straight();
    s.pattern = userPatternIndex();
    s.user[(size_t) Lane::openHat][2] = 'x';
    s.user[(size_t) Lane::closedHat][3] = 'x';
    bool choked = false;
    for (const auto& e : GrooveEngine::renderClip (s, 4.0))
        if (e.note == 46 && ! e.isNoteOn())
            choked = std::abs (e.ppq - 0.75) < 1.0e-9;
    CHECK (choked);

    // The note maps: a 16-pad rack keeps every drum on its pads, each on its own note.
    for (int map = 0; map < numNoteMaps; ++map)
    {
        std::set<int> used;
        for (int l = 0; l < numLanes; ++l)
        {
            used.insert (noteMapNote (map, l));
            if (map == 1)
                CHECK (noteMapNote (map, l) >= 36 && noteMapNote (map, l) <= 51);
        }
        CHECK ((int) used.size() == numLanes);
        CHECK (std::string (noteMapName (map)).size() > 0);
    }
    // A tom run never lands on another drum's note.
    auto t = straight();
    t.pattern = 2;
    t.fillEveryBars = 1;
    t.fillStyle = FillStyle::tomRun;
    for (int l = 0; l < numLanes; ++l)
        t.notes[(size_t) l] = noteMapNote (3, l);
    for (const auto& e : GrooveEngine::renderClip (t, 4.0))
        if (e.isNoteOn() && e.lane == (int) Lane::tom)
            for (int l = 0; l < numLanes; ++l)
                CHECK (l == (int) Lane::tom || e.note != t.notes[(size_t) l]);

    // Bass space: a four-on-the-floor kick's pick-up only at the end of four bars.
    auto b = straight();
    b.pattern = userPatternIndex();
    for (int i = 0; i < userPatternLength; ++i)
        b.user[(size_t) Lane::kick][(size_t) i] = i % 4 == 0 || i % 16 == 14 ? 'x' : '.';
    CHECK (countOns (GrooveEngine::renderClip (b, 16.0), 36) == 20);
    b.bassSpace = true;
    CHECK (countOns (GrooveEngine::renderClip (b, 16.0), 36) == 17);

    // A kick on an off 16th swings with the hats; on the beat it never moves.
    auto k = straight();
    k.pattern = userPatternIndex();
    k.user[(size_t) Lane::kick][0] = 'x';
    k.user[(size_t) Lane::kick][3] = 'x';
    k.swing = 1.0f;
    std::vector<double> kicks;
    for (const auto& e : GrooveEngine::renderClip (k, 4.0))
        if (e.isNoteOn() && e.note == 36)
            kicks.push_back (e.ppq);
    CHECK (kicks.size() == 2 && std::abs (kicks[0]) < 1.0e-9 && std::abs (kicks[1] - (0.75 + stepLength / 3.0)) < 1.0e-9);

    // A groove prepared ahead plays exactly as the one the engine builds itself.
    auto d = straight();
    d.pattern = 5;
    d.variationEvery = 4;
    GrooveEngine::Prepared ready;
    GrooveEngine::prepare (ready, d);
    GrooveEngine a, c;
    a.setPrepared (&ready);
    std::vector<NoteEvent> ea, ec;
    a.render (0.0, 32.0, d, ea);
    c.render (0.0, 32.0, d, ec);
    CHECK (ea.size() == ec.size());
    for (size_t i = 0; i < std::min (ea.size(), ec.size()); ++i)
        CHECK (ea[i].note == ec[i].note && ea[i].velocity == ec[i].velocity && ea[i].ppq == ec[i].ppq);

    // The drop lifts the groove: the open hat on the offbeats.
    auto soulful = drumPatterns()[5];   // Soulful Sunday: no open hat
    fitPattern (soulful, 32);
    CHECK (countHits (soulful[Lane::openHat]) == 0);
    CHECK (countHits (applySection (soulful, Section::drop)[Lane::openHat]) == 8);
}

static void testJackinPianoDoesNotGrowA909Turnaround()
{
    int piano = -1, jack = -1;
    for (size_t i = 0; i < drumPatterns().size(); ++i)
    {
        if (drumPatterns()[i].name == "Jackin' Piano Bounce") piano = (int) i;
        if (drumPatterns()[i].name == "Chicago 909") jack = (int) i;
    }
    CHECK (piano >= 0 && jack >= 0);

    auto inJackWindow = [] (const DrumSettings& s, int note)
    {
        int n = 0;
        for (const auto& e : GrooveEngine::renderClip (s, 16.0))
            if (e.isNoteOn() && e.note == note && e.ppq > 15.15 && e.ppq < 15.65)
                ++n;
        return n;
    };

    int pianoExtras = 0, jackExtras = 0;
    for (std::uint32_t seed = 1; seed <= 40; ++seed)
    {
        auto s = straight();
        s.humanize = 1.0f;
        s.humanizeSeed = seed;
        s.pattern = piano;
        pianoExtras += inJackWindow (s, 39);
        s.pattern = jack;
        jackExtras += inJackWindow (s, 38);
    }
    CHECK (pianoExtras == 0);   // Jackin' Piano keeps its own clap; no 909 pickup
    CHECK (jackExtras > 0);     // Jackin' still turns the phrase around
}

static void testBeatSeedRefreshesTurnarounds()
{
    auto a = straight();
    a.pattern = 0;
    a.variationEvery = 4;
    a.riffSeed = 1;
    GrooveEngine::Prepared first;
    GrooveEngine::prepare (first, a);

    DrumSettings b = a;
    bool differ = false;
    for (std::uint32_t seed = 2; seed < 30 && ! differ; ++seed)
    {
        b.riffSeed = seed;
        GrooveEngine::Prepared other;
        GrooveEngine::prepare (other, b);
        differ = other.variations[0].lanes != first.variations[0].lanes;
    }
    CHECK (differ);
    CHECK (! GrooveEngine::samePattern (a, b));

    // A pattern prepared for the old seed must not be reused after the seed changes.
    GrooveEngine live;
    live.setPrepared (&first);
    std::vector<NoteEvent> played, fresh;
    live.render (0.0, 16.0, b, played);
    GrooveEngine again;
    again.render (0.0, 16.0, b, fresh);
    CHECK (played.size() == fresh.size());
    for (size_t i = 0; i < std::min (played.size(), fresh.size()); ++i)
        CHECK (played[i].note == fresh[i].note && played[i].velocity == fresh[i].velocity
               && std::abs (played[i].ppq - fresh[i].ppq) < 1.0e-9);
}

static void testPreviewVelocityMatchesPlayback()
{
    auto s = straight();
    s.pattern = userPatternIndex();
    s.accentGroove = 0.85f;
    s.user[(size_t) Lane::closedHat][0] = 'x';
    s.user[(size_t) Lane::closedHat][1] = 'g';
    s.user[(size_t) Lane::closedHat][2] = 'X';
    s.user[(size_t) Lane::openHat][6] = 'x';

    const int offbeat = GrooveEngine::previewStepVelocity (s, (int) Lane::closedHat, 2, 'X');
    const int downbeat = GrooveEngine::previewStepVelocity (s, (int) Lane::closedHat, 0, 'x');
    const int ghost = GrooveEngine::previewStepVelocity (s, (int) Lane::closedHat, 1, 'g');
    CHECK (offbeat > downbeat && downbeat > ghost);
    CHECK (GrooveEngine::previewStepVelocity (s, (int) Lane::kick, 0, '.') == 0);

    for (const auto& e : GrooveEngine::renderClip (s, 4.0))
        if (e.isNoteOn())
        {
            const int step = (int) std::lround (e.ppq / stepLength);
            const char symbol = s.user[(size_t) e.lane][(size_t) step];
            CHECK (e.velocity == GrooveEngine::previewStepVelocity (s, e.lane, step, symbol));
        }
}

static const DrumPattern* presetNamed (const char* name)
{
    for (const auto& p : drumPatterns())
        if (p.name == name)
            return &p;
    return nullptr;
}

static int presetIndex (const char* name)
{
    const auto& presets = drumPatterns();
    for (int i = 0; i < (int) presets.size(); ++i)
        if (presets[(size_t) i].name == name)
            return i;
    return -1;
}

static int oddSixteenths (const DrumPattern& p)
{
    int odd = 0;
    for (int l = 1; l < numLanes; ++l)
        for (int i = 1; i < p.length(); i += 2)
            odd += isHit (p.lanes[(size_t) l][(size_t) i]) ? 1 : 0;
    return odd;
}

static void testStyleCoherence()
{
    // Chill does not grow the busy 16th shaker the house filler would add.
    int chillOdd = 0, houseOdd = 0;
    for (std::uint32_t seed = 1; seed <= 60; ++seed)
    {
        chillOdd += oddSixteenths (makeRandomPattern (seed, 0.0f, categoryIndex ("Chill & Pads")));
        houseOdd += oddSixteenths (makeRandomPattern (seed, 0.0f, categoryIndex ("Piano House")));
    }
    CHECK (chillOdd < houseOdd);

    const auto* twoStep = presetNamed ("Two-Step");
    const auto* broken = presetNamed ("Broken Beat");
    const auto* chill = presetNamed ("Chill House");
    const auto* afro = presetNamed ("Afro Son Clave");
    CHECK (twoStep != nullptr && broken != nullptr && chill != nullptr && afro != nullptr);

    for (const DrumPattern* src : { twoStep, broken, chill })
    {
        const auto build = applySection (*src, Section::buildup);
        const auto drop = applySection (*src, Section::drop);
        CHECK (build[Lane::kick] == src->lanes[(size_t) Lane::kick]);
        CHECK (build[Lane::closedHat] == src->lanes[(size_t) Lane::closedHat]);
        CHECK (build[Lane::openHat] == src->lanes[(size_t) Lane::openHat]);
        CHECK (countHits (build[Lane::snare]) > countHits ((*src)[Lane::snare]));
        CHECK (drop[Lane::kick] == src->lanes[(size_t) Lane::kick]);
        CHECK (drop[Lane::openHat] == src->lanes[(size_t) Lane::openHat]);
        CHECK (drop[Lane::shaker] == src->lanes[(size_t) Lane::shaker]);
    }

    auto gained = [] (const std::string& before, const std::string& after, int step)
    {
        const char was = step < (int) before.size() ? before[(size_t) step] : '.';
        const char now = step < (int) after.size() ? after[(size_t) step] : '.';
        return ! isHit (was) && isHit (now);
    };
    int garageTom = 0, garageOpen = 0, garageChanged = 0;
    int afroTom = 0, afroOpen = 0, afroPerc = 0;
    int neoKick = 0, chillSame = 0, chillChanged = 0;
    for (std::uint32_t seed = 1; seed <= 40; ++seed)
    {
        const auto g = makeVariation (*twoStep, seed);
        const int end = g.length() - 16;
        garageTom += gained ((*twoStep)[Lane::tom], g[Lane::tom], end + 15) ? 1 : 0;
        garageOpen += g[Lane::openHat][(size_t) (end + 14)] == 'X' ? 1 : 0;
        garageChanged += g.lanes != twoStep->lanes ? 1 : 0;

        const auto a = makeVariation (*afro, seed);
        const int aEnd = a.length() - 16;
        afroTom += countHits (a[Lane::tom]) > countHits ((*afro)[Lane::tom]) ? 1 : 0;
        afroOpen += a[Lane::openHat][(size_t) (aEnd + 14)] == 'X' ? 1 : 0;
        afroPerc += (gained ((*afro)[Lane::conga], a[Lane::conga], aEnd + 15)
                     || gained ((*afro)[Lane::shaker], a[Lane::shaker], aEnd + 15)
                     || gained ((*afro)[Lane::rim], a[Lane::rim], aEnd + 14)) ? 1 : 0;

        neoKick += makeVariation (*broken, seed)[Lane::kick] != (*broken)[Lane::kick] ? 1 : 0;
        const bool same = makeVariation (*chill, seed).lanes == chill->lanes;
        chillSame += same ? 1 : 0;
        chillChanged += same ? 0 : 1;
    }
    CHECK (garageTom == 0 && garageOpen == 0 && garageChanged >= 35);
    CHECK (afroTom == 0 && afroOpen == 0 && afroPerc >= 20);
    CHECK (neoKick == 0);
    CHECK (chillSame >= 8 && chillChanged >= 15);

    auto hat = [] (int pattern, int step)
    {
        auto s = straight();
        s.pattern = pattern;
        s.accentGroove = 1.0f;
        return GrooveEngine::previewStepVelocity (s, (int) Lane::closedHat, step, 'x');
    };
    const int jack = presetIndex ("Chicago 909");
    const int neo = presetIndex ("Broken Beat");
    CHECK (jack >= 0 && neo >= 0);
    CHECK (hat (0, 2) > hat (0, 3));                 // piano house: the offbeat
    CHECK (hat (jack, 3) > hat (jack, 2));           // jackin': the swung 16th
    CHECK (hat (neo, 0) > hat (neo, 2));             // neo soul: the downbeat, softer hats

    for (long long bar = 0; bar < 16; ++bar)
    {
        const auto house = GrooveEngine::effectiveFillStyle (FillStyle::mix, bar, 0);
        const auto uk = GrooveEngine::effectiveFillStyle (FillStyle::mix, bar, categoryIndex ("Garage & UK"));
        const auto pads = GrooveEngine::effectiveFillStyle (FillStyle::mix, bar, categoryIndex ("Chill & Pads"));
        CHECK (house != FillStyle::mix && uk != FillStyle::mix && pads != FillStyle::mix);
        CHECK (uk != FillStyle::tomRun && uk != FillStyle::kickBuild);
        CHECK (pads != FillStyle::snareRoll && pads != FillStyle::tomRun && pads != FillStyle::kickBuild);
    }
}

static std::string hitMask (const DrumPattern& p)
{
    std::string k;
    for (const auto& line : p.lanes)
        for (char c : line)
            k += isHit (c) ? 'x' : '.';
    return k;
}

static int hitDistance (const DrumPattern& a, const DrumPattern& b)
{
    const auto ka = hitMask (a), kb = hitMask (b);
    int d = 0;
    for (size_t i = 0; i < ka.size(); ++i)
        d += ka[i] != kb[i] ? 1 : 0;
    return d;
}

static bool onBeats (const DrumPattern& p, Lane lane, std::initializer_list<int> steps)
{
    for (int s : steps)
        if (! isHit (p[lane][(size_t) s]))
            return false;
    return true;
}

/** Headless audit: 20 seeds per genre through makeRandomPattern (NEW BEAT), the engine
    regenerate path, and makeVariation. Diversity is the rhythm, not velocity or humanize. */
static void testGenreAudit()
{
    constexpr int nSeeds = 20;
    constexpr float density = 0.5f;
    for (int g = 0; g < (int) grooveCategories().size(); ++g)
    {
        std::set<std::string> uniq;
        int distSum = 0, varied = 0;
        int four = 0, skip = 0, clap = 0, openOff = 0, offHat = 0, oddHat = 0, perc = 0;
        int tribal = 0, t332 = 0, kickSync = 0, snareSync = 0, snare = 0, tamb = 0;
        int backLate = 0;
        double swingSum = 0;
        int swingN = 0;
        DrumPattern prev;
        bool havePrev = false;

        for (int seed = 1; seed <= nSeeds; ++seed)
        {
            const auto p = makeRandomPattern ((std::uint32_t) seed, density, g);
            uniq.insert (hitMask (p));
            if (havePrev)
                distSum += hitDistance (prev, p);
            prev = p;
            havePrev = true;
            varied += hitMask (makeVariation (p, (std::uint32_t) seed * 17u + 3u)) != hitMask (p) ? 1 : 0;

            four += onBeats (p, Lane::kick, { 0, 4, 8, 12, 16, 20, 24, 28 }) ? 1 : 0;
            int kickBeats = 0;
            for (int s : { 0, 4, 8, 12 })
                kickBeats += isHit (p[Lane::kick][(size_t) s]) ? 1 : 0;
            skip += (kickBeats >= 1 && kickBeats <= 2) ? 1 : 0;
            clap += onBeats (p, Lane::clap, { 4, 12 }) ? 1 : 0;
            int opens = 0, odds = 0, offs = 0;
            for (int s : { 2, 6, 10, 14 })
            {
                opens += isHit (p[Lane::openHat][(size_t) s]) ? 1 : 0;
                offs += isHit (p[Lane::openHat][(size_t) s]) || isHit (p[Lane::closedHat][(size_t) s]) ? 1 : 0;
            }
            openOff += opens >= 3 ? 1 : 0;
            offHat += offs >= 3 ? 1 : 0;
            for (int i = 1; i < 16; i += 2)
                odds += isHit (p[Lane::closedHat][(size_t) i]) || isHit (p[Lane::openHat][(size_t) i]) ? 1 : 0;
            oddHat += odds >= 2 ? 1 : 0;
            bool percHit = false, syncKick = false, syncSnare = false;
            for (int i = 0; i < 16; ++i)
            {
                const bool off = i % 4 != 0;
                if (off && isHit (p[Lane::kick][(size_t) i]))
                    syncKick = true;
                if (off && isHit (p[Lane::snare][(size_t) i]))
                    syncSnare = true;
                for (Lane l : { Lane::conga, Lane::cowbell, Lane::rim, Lane::tom, Lane::shaker, Lane::tambourine })
                    if (off && isHit (p[l][(size_t) i]))
                        percHit = true;
            }
            perc += percHit ? 1 : 0;
            kickSync += syncKick ? 1 : 0;
            snareSync += syncSnare ? 1 : 0;
            int lines = 0;
            for (Lane l : { Lane::conga, Lane::tom, Lane::shaker, Lane::rim, Lane::cowbell })
                lines += std::any_of (p[l].begin(), p[l].end(), isHit) ? 1 : 0;
            tribal += lines >= 2 ? 1 : 0;
            auto dotted = [] (const std::string& line)
            {
                int n = 0;
                for (int s : { 0, 3, 6, 9, 12 })
                    if (s < (int) line.size() && isHit (line[(size_t) s]))
                        ++n;
                return n >= 4;
            };
            t332 += (dotted (p[Lane::conga]) || dotted (p[Lane::shaker]) || dotted (p[Lane::rim])) ? 1 : 0;
            snare += std::any_of (p[Lane::snare].begin(), p[Lane::snare].end(), isHit) ? 1 : 0;
            tamb += std::any_of (p[Lane::tambourine].begin(), p[Lane::tambourine].end(), isHit) ? 1 : 0;

            DrumSettings set;
            set.pattern = randomPatternIndex();
            set.riffSeed = (std::uint32_t) seed;
            set.density = density;
            set.randomGenre = g;
            set.swing = genreSwing (g);
            set.humanize = 0.0f;
            set.accentGroove = 0.85f;
            set.genreFeel = true;
            const auto ev = GrooveEngine::renderClip (set, 8.0);
            if (seed == 1)
            {
                std::printf ("%s", grooveCategories()[(size_t) g]);
                for (int l = 0; l < numLanes; ++l)
                    if (std::any_of (p.lanes[(size_t) l].begin(), p.lanes[(size_t) l].end(), isHit))
                        std::printf ("\n  %s %s", laneShortName (l), p.lanes[(size_t) l].c_str());
                std::printf ("\n  vel");
                int shown = 0;
                for (const auto& e : ev)
                    if (e.isNoteOn() && shown < 8)
                    {
                        std::printf (" %s@%.3f=%d", laneShortName (e.lane), e.ppq, e.velocity);
                        ++shown;
                    }
                std::printf ("\n");
            }
            for (int l = 0; l < numLanes; ++l)
            {
                int ons = 0, expect = 0;
                for (const auto& e : ev)
                    if (e.isNoteOn() && e.lane == l)
                        ++ons;
                for (int i = 0; i < p.length(); ++i)
                {
                    const char c = p.lanes[(size_t) l][(size_t) i];
                    if (! isHit (c))
                        continue;
                    // One hi-hat: a closed hat on the open hat's step does not sound.
                    if (l == (int) Lane::closedHat && isHit (p[Lane::openHat][(size_t) i]))
                        continue;
                    expect += (c == 'f' && l != (int) Lane::kick) ? 2 : 1;
                }
                CHECK (ons == expect);
            }
            for (const auto& e : ev)
            {
                if (! e.isNoteOn())
                    continue;
                const int step = (int) std::floor (e.ppq / stepLength + 1.0e-6);
                const double straight = step * stepLength;
                if ((e.lane == (int) Lane::closedHat || e.lane == (int) Lane::openHat) && step % 2 == 1 && step < 32)
                {
                    swingSum += (e.ppq - (step - 1) * stepLength) / (2.0 * stepLength) * 100.0;
                    ++swingN;
                }
                if ((e.lane == (int) Lane::snare || e.lane == (int) Lane::clap || e.lane == (int) Lane::rim)
                    && e.ppq > straight + 0.008)
                    ++backLate;
            }
        }

        const int meanDist = distSum / (nSeeds - 1);
        const double swingHeard = swingN ? swingSum / swingN : 0.0;
        std::printf ("  %s uniq %d/%d dist %d var %d swing %.1f%% four %d skip %d clap %d open %d\n",
                     grooveCategories()[(size_t) g], (int) uniq.size(), nSeeds, meanDist, varied, swingHeard,
                     four, skip, clap, openOff);
        CHECK ((int) uniq.size() >= 16);
        CHECK (meanDist >= 12);
        CHECK (varied >= 12);

        const char* name = grooveCategories()[(size_t) g];
        if (std::string (name) == "Piano House" || name == std::string ("Soulful"))
        {
            CHECK (four == nSeeds && clap >= 18 && openOff >= 16);
        }
        else if (std::string (name) == "Deep")
        {
            // The offbeat hat always, open or (as often in deep house) closed.
            CHECK (four == nSeeds && clap >= 18 && offHat >= 18 && openOff >= 6 && openOff <= 18);
        }
        else if (std::string (name) == "Jackin'")
        {
            // The offbeat hat always: mostly the 909 open hat, else the closed hat with its swung ghosts.
            // (the jackin' reinforcement keeps the 909 open hat on every offbeat, as the Arranger does)
            CHECK (four == nSeeds && clap == nSeeds && offHat == nSeeds && openOff >= 10
                   && oddHat >= 16 && perc >= 14);
            CHECK (swingHeard >= 56.0 && swingHeard <= 62.5);
        }
        else if (std::string (name) == "Jackin' Piano")
        {
            CHECK (four == nSeeds && clap >= 18);
            CHECK (swingHeard >= 56.0 && swingHeard <= 62.5);
        }
        else if (std::string (name) == "Garage & UK")
        {
            CHECK (skip >= 16);
            CHECK (swingHeard >= 60.0);
        }
        else if (std::string (name) == "Afro & Latin")
        {
            CHECK (tribal >= 16 && t332 >= 14);
        }
        else if (std::string (name) == "Neo Soul & Broken")
        {
            CHECK (four == 0 && kickSync >= 18 && snareSync >= 14 && backLate >= 20);
        }
        else if (std::string (name) == "Chill & Pads")
        {
            CHECK (backLate >= 10);
        }
        else if (std::string (name) == "Funky & Disco")
        {
            CHECK (four == nSeeds && openOff >= 16 && snare >= 12);
        }
        else if (std::string (name) == "'90s Piano House")
        {
            CHECK (four == nSeeds && clap >= 18 && openOff >= 16 && snare >= 12);
        }
        else if (std::string (name) == "Gospel")
        {
            CHECK (four == nSeeds && clap >= 18 && snare >= 12 && tamb >= 12);
        }
        else if (std::string (name) == "Dance Stabs")
        {
            CHECK (four == nSeeds && openOff >= 16 && clap >= 18);
            CHECK (swingHeard < 54.0);
        }
    }
}

/** NEW BEAT, heard as MIDI: for every genre, many seeds through the engine. Same seed = the same
    note stream; other seeds = other onsets (not only other velocities), on more than one drum;
    no beat dominates; and the genre's frame (four on the floor, two-step, broken kick, backbeat)
    holds on every seed. */
static void testRandomBeatDiversityInMidi()
{
    constexpr int nSeeds = 48;
    const int numGenres = (int) grooveCategories().size();
    for (int g = 0; g < numGenres; ++g)
    {
        const std::string name = grooveCategories()[(size_t) g];
        std::map<std::string, int> beats;                  // onsets only (lane + 16th), no velocity
        std::array<std::set<std::string>, numLanes> laneLines;
        int sameAsPrevious = 0, fourFloor = 0, backbeat = 0, velocityOnly = 0, withSnare = 0;
        std::string previous;

        for (int seed = 1; seed <= nSeeds; ++seed)
        {
            DrumSettings set;
            set.pattern = randomPatternIndex();
            set.riffSeed = (std::uint32_t) (seed * 7919);
            set.density = (float) (seed % 4) / 3.0f;
            set.randomGenre = g;
            set.swing = genreSwing (g);
            set.humanize = 0.0f;
            const auto ev = GrooveEngine::renderClip (set, 8.0);
            CHECK (wellFormed (ev));

            // Same seed, same MIDI (times, notes and velocities).
            const auto again = GrooveEngine::renderClip (set, 8.0);
            bool identical = again.size() == ev.size();
            for (size_t i = 0; identical && i < ev.size(); ++i)
                identical = ev[i].ppq == again[i].ppq && ev[i].note == again[i].note && ev[i].velocity == again[i].velocity;
            CHECK (identical);

            std::array<std::string, numLanes> lines;
            for (auto& l : lines)
                l.assign (32, '.');
            for (const auto& e : ev)
                if (e.isNoteOn())
                {
                    const int step = std::clamp ((int) std::lround (e.ppq / stepLength - 0.4), 0, 31);   // swing and pocket land late
                    lines[(size_t) e.lane][(size_t) step] = 'x';
                }
            std::string beat;
            for (int l = 0; l < numLanes; ++l)
            {
                beat += lines[(size_t) l];
                laneLines[(size_t) l].insert (lines[(size_t) l]);
            }
            sameAsPrevious += beat == previous ? 1 : 0;
            if (beats.count (beat) > 0)
                ++velocityOnly;   // (at most other velocities: the same onsets as a beat before)
            ++beats[beat];
            previous = beat;

            const auto& kick = lines[(size_t) Lane::kick];
            fourFloor += kick[0] == 'x' && kick[4] == 'x' && kick[8] == 'x' && kick[12] == 'x' && kick[16] == 'x'
                      && kick[20] == 'x' && kick[24] == 'x' && kick[28] == 'x' ? 1 : 0;
            bool back = true;
            // (a broken beat may push or drag its second backbeat)
            const std::vector<int> backbeats = name == "Neo Soul & Broken" ? std::vector<int> { 4, 20 } : std::vector<int> { 4, 12, 20, 28 };
            for (int at : backbeats)
                back = back && (lines[(size_t) Lane::snare][(size_t) at] == 'x' || lines[(size_t) Lane::clap][(size_t) at] == 'x'
                                || lines[(size_t) Lane::rim][(size_t) at] == 'x');
            const bool halfTime = lines[(size_t) Lane::snare][8] == 'x' || lines[(size_t) Lane::clap][8] == 'x'
                               || lines[(size_t) Lane::rim][8] == 'x';
            backbeat += back || halfTime ? 1 : 0;
            withSnare += lines[(size_t) Lane::snare].find ('x') != std::string::npos ? 1 : 0;
        }

        int top = 0, lanesThatMove = 0;
        for (const auto& b : beats)
            top = std::max (top, b.second);
        for (const auto& l : laneLines)
            lanesThatMove += l.size() >= 3 ? 1 : 0;
        std::printf ("  %s: %d different beats of %d, the commonest %d, %d drums move, %d repeats in a row\n",
                     name.c_str(), (int) beats.size(), nSeeds, top, lanesThatMove, sameAsPrevious);

        CHECK ((int) beats.size() * 10 >= nSeeds * 7);   // at least 70% of the seeds: other onsets
        CHECK (top * 10 <= nSeeds);                      // no beat comes back on more than 10% of the seeds
        CHECK (sameAsPrevious <= 1);
        CHECK (velocityOnly * 10 <= nSeeds * 3);
        CHECK (lanesThatMove >= 4);                      // more than the hats change
        if (name == "Afro & Latin" || name == "Latin House")
        {
            // Afro: the clap (or the rim) from the first kick in most beats; Latin: with the clave the clap
            // often gives way. The snare is one voice among the percussion, not a fixed backbeat.
            CHECK (backbeat * 2 >= nSeeds);
            (void) withSnare;
        }
        else
            CHECK (backbeat >= nSeeds - 2);

        if (name == "Garage & UK")
            CHECK (fourFloor <= nSeeds / 4);
        else if (name == "Neo Soul & Broken")
            CHECK (fourFloor == 0);
        else if (name == "Chill & Pads")
            CHECK (fourFloor < nSeeds && fourFloor >= nSeeds / 3);
        else
            CHECK (fourFloor == nSeeds);
    }
}

/** A section that takes the backbeat out (intro, break, outro) keeps it out: the jackin'
    turnaround doesn't bring the clap or the snare back at the end of its phrases. */
static void testJackinTurnaroundRespectsSections()
{
    for (size_t i = 0; i < drumPatterns().size(); ++i)
    {
        if (drumPatterns()[i].category != "Jackin'")
            continue;
        for (auto section : { Section::intro, Section::breakdown, Section::outro })
        {
            DrumSettings s;
            s.pattern = (int) i;
            s.section = section;
            s.humanize = 1.0f;
            int backbeat = 0;
            for (const auto& e : GrooveEngine::renderClip (s, 64.0))
                backbeat += e.isNoteOn() && (e.lane == (int) Lane::snare || e.lane == (int) Lane::clap) ? 1 : 0;
            CHECK (backbeat == 0);
        }
    }
}


// A host's count-in or pre-roll plays negative beats: a note due to end before beat 0 must get its
// note-off (with -1 as the "not sounding" mark, it never did, and the next note-on hung it).
static void testCountInNoHungNotes()
{
    int hung = 0;
    for (int p = 0; p < (int) drumPatterns().size(); p += 3)
    {
        DrumSettings s;
        s.pattern = p;
        GrooveEngine engine;
        std::vector<NoteEvent> events;
        for (double t = -4.0; t < 8.0; t += 0.0731)
            engine.render (t, t + 0.0731, s, events);
        std::map<std::pair<int, int>, int> on;
        for (const auto& e : events)
        {
            if (e.velocity < 0 || e.note < 0) continue;
            auto& n = on[{ e.note, e.lane }];
            if (e.isNoteOn()) { if (n > 0) ++hung; n = 1; }
            else n = 0;
        }
    }
    std::printf ("count-in: %d note-ons over a note still sounding\n", hung);
    CHECK (hung == 0);
}

int main()
{
    testPreviewVelocityMatchesPlayback();
    testBeatSeedRefreshesTurnarounds();
    testJackinPianoDoesNotGrowA909Turnaround();
    testSongPhrasesAndSeams();
    testMidiChokeMapsAndBassSpace();
    testEarlyTemplateHitsAcrossBlocks();
    testDrumFeel();
    testNewFills();
    testJackinGroove();
    testFourBarGrooves();
    testKickAlwaysOnTheGrid();
    testPartsSectionsAndLanes();
    testCountInNoHungNotes();
    testPresets();
    testAccentGroove();
    testHatsOnTheSameStep();
    testJackinCharacter();
    testGenresHaveDistinctGrooves();
    testLanes();
    testRenderBasics();
    testSwingAndHumanize();
    testMuteMappingAndLevels();
    testSections();
    testRandomBeats();
    testFillsAndVariations();
    testStyleCoherence();
    testGenreAudit();
    testRandomBeatDiversityInMidi();
    testJackinTurnaroundRespectsSections();
    testUserPatternAndFlams();
    testArrangement();

    // The rows past the browser (Techno, Electro House): their own beats, named, never the Dance Stabs beat of the seed.
    for (int row : { technoRow, electroHouseRow })
    {
        CHECK (categoryIndex (genreRowName (row)) == row);
        int differ = 0;
        for (std::uint32_t seed = 1; seed <= 24; ++seed)
        {
            const auto mine = makeRandomPattern (seed, 0.5f, row), dance = makeRandomPattern (seed, 0.5f, 12);
            CHECK (mine.category == genreRowName (row));
            CHECK (mine[Lane::kick][0] != '.' && mine[Lane::kick][4] != '.');
            differ += mine.lanes != dance.lanes ? 1 : 0;
        }
        CHECK (differ >= 20);
    }

    if (failures == 0)
        std::printf ("All engine tests passed.\n");
    return failures == 0 ? 0 : 1;
}
