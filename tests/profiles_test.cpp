// SPDX-License-Identifier: MIT

// Tests where the games' sends to aux bus A go (citrusf2::SetUpSends): which sounds write their send A as CC91, and
// the reverb time of the effect on bus A. Tests the start of a state with a low-pass too (citrusf2::SetUpArrangement).

#include "profiles.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ntdlib/ctr/snd/starting_tracks.h"
#include "ntdlib/sar/formats.h"
#include "ntdlib/sequence_export/consoles.h"
#include "ntdlib/sequence_export/filter.h"
#include "ntdlib/sequence_export/performance.h"
#include "ntdlib/sequence_export/settings.h"
#include "ntdlib/testing/sar_files.h"
#include "seqlib/midi/reverb.h"
#include "xsflib/testing/check.h"

namespace
{

using ntdlib::ctr::snd::SequenceArrangement;
using ntdlib::sequence_export::Cc91Effect;
using ntdlib::sequence_export::PerformOptions;
using ntdlib::sequence_export::Sends;
using ntdlib::sequence_export::Settings;
using ntdlib::sequence_export::steps::ReverbKind;

constexpr uint8_t kArchiveEffects = ntdlib::ctr::snd::SequenceStart::kArchiveEffects;

// The SHA-1s of four sound archives: Flower Town's, Ocarina of Time 3D's, New Leaf's and Island Tour's.
constexpr const char* kFlowerTown = "331b572b09819830436fe8a09673b22fc6f7bdae";
constexpr const char* kOcarinaOfTime3D = "c3fdb98e65e6143d76e6d971cfaaac058455300d";
constexpr const char* kNewLeaf = "54f0fbc801c85ea2035219923aa4cd955e6f4cc7";
constexpr const char* kIslandTour = "e9d5d40aa7b034360905ecb171a5825b37688c6c";

// The SHA-1 of the Plaza's sound archive in the update v14.6.0.
constexpr const char* kPlaza = "33b514ee80f6a6df3034bc8774235e40dfa52d1c";

// Where the send A of the sound `sound` goes: the settings' sends and the effect behind CC91, as SetUpSends sets them
// from the 3DS settings, by default or with --reverb.
struct Sent
{
    Sends sends;
    std::optional<Cc91Effect> effect;
};

Sent RoutingOf(std::string_view archive_sha1, std::string_view sound, uint8_t game_effect, bool reverb = false)
{
    PerformOptions perform;
    Settings settings = ntdlib::sequence_export::CtrSettings();
    if (reverb)
    {
        settings.sends = Sends::kReverb;
    }

    citrusf2::SetUpSends(archive_sha1, sound, game_effect, perform, settings);

    return {settings.sends, perform.cc91_effects[0]};
}

// Whether the send goes out as CC91 to an effect of the kind `kind`, with General MIDI 2's Reverb Time `value`, or no
// time for -1.
bool GoesToEffect(const Sent& sent, ReverbKind kind, int value)
{
    if (sent.sends != Sends::kReverb || !sent.effect || sent.effect->kind != kind)
    {
        return false;
    }

    const std::vector<seqlib::midi::Performance::ReverbTime>& times = sent.effect->times;
    if (value < 0)
    {
        return times.empty();
    }

    return times.size() == 1 && seqlib::midi::ReverbTimeValue(times[0].seconds) == value;
}

// Whether CC91 stays at 0.
bool StaysDry(const Sent& sent)
{
    return sent.sends == Sends::kNone && !sent.effect;
}

// A game with a reverb on bus A for the whole archive writes every sound's send, with the reverb's time. No model
// follows the reverb of the DSP's firmware that Flower Town runs, and its files get no time.
void TestArchiveReverb()
{
    XSFLIB_CHECK(GoesToEffect(RoutingOf(kOcarinaOfTime3D, "NA_BGM_FIELD", kArchiveEffects), ReverbKind::kReverb, 94));
    XSFLIB_CHECK(GoesToEffect(RoutingOf(kFlowerTown, "BGM_FLOWER_TOWN", kArchiveEffects), ReverbKind::kReverb, -1));
}

// A game with a delay on bus A writes the send too, with the time of the delay's repeats: Island Tour's 165 ms with a
// feedback of 0.45, value 52.
void TestArchiveDelay()
{
    XSFLIB_CHECK(GoesToEffect(RoutingOf(kIslandTour, "SEQ_BGM_MENU", kArchiveEffects), ReverbKind::kEcho, 52));
}

// Only the Plaza's sound test plays Flower Town's SOUNDLIST_ sounds. It plays them dry.
void TestSoundTest()
{
    XSFLIB_CHECK(StaysDry(RoutingOf(kFlowerTown, "SOUNDLIST_TITLE", kArchiveEffects)));
    XSFLIB_CHECK(StaysDry(RoutingOf(kFlowerTown, "SOUNDLIST_FLOWER_MEISTER", kArchiveEffects, true)));
}

// New Leaf has no effect for the archive. Its club's effect 0 is a reverb.
void TestGameEffects()
{
    XSFLIB_CHECK(StaysDry(RoutingOf(kNewLeaf, "SEQ_BGM_IND_MUSEUM", kArchiveEffects)));
    XSFLIB_CHECK(GoesToEffect(RoutingOf(kNewLeaf, "SEQ_BGM_DJ_HS_HANIWA", 0), ReverbKind::kReverb, 47));
    XSFLIB_CHECK(StaysDry(RoutingOf(kNewLeaf, "SEQ_BGM_DJ_HS_HANIWA", 1)));
}

// An archive that ntdlib's table of the games' effects doesn't list keeps CC91 at 0 by default. --reverb writes its
// send A as CC91, to an effect whose time isn't known.
void TestUnknownGames()
{
    const Sent by_default = RoutingOf("", "SOUNDLIST_TITLE", kArchiveEffects);
    const Sent with_reverb = RoutingOf("", "SOUNDLIST_TITLE", kArchiveEffects, true);

    XSFLIB_CHECK(by_default.sends == Sends::kNone && !by_default.effect);
    XSFLIB_CHECK(GoesToEffect(with_reverb, ReverbKind::kReverb, -1) && with_reverb.effect->start_preset == -1);
}

// A few archives of each kind in ntdlib's table of the games' effects. Those with a reverb or a delay on bus A write
// the send, by default and with --reverb. The others keep CC91 at 0, even with --reverb: New Leaf, Happy Home Designer
// and the games that put nothing on bus A. ntdlib's ctr_game_effects test covers every archive of the table, and the
// table cites the addresses in each game's code.
void TestTableArchives()
{
    const char* const kReverb[] = {
        "1dd919adf21565f9d9399907f49d610068685cda", // Pokémon X, by the table by program ID
        kPlaza,
        "ff5231c919ad81331321e6e29e24d84bbf2127cc", // System Settings
        kFlowerTown,                                // the firmware's reverb
    };
    const char* const kDelay[] = {
        "03cdddad0cb59b6f90dd7cc6727873701f4300b9", // Luigi's Mansion, the firmware's delay
        kIslandTour,
    };
    const char* const kDry[] = {
        kNewLeaf,
        "30c98d66881296eda5e676964918e7003b403c75", // Happy Home Designer, the other USA release
        "d14849826e1df1dd543938dc9313afdbb9d82147", // Mii Trek
        "35b72405134e662e160c950c62509cb8a84b3e47", // Majora's Mask 3D
    };

    for (const char* sha1 : kReverb)
    {
        for (const bool reverb : {false, true})
        {
            const Sent sent = RoutingOf(sha1, "", kArchiveEffects, reverb);
            XSFLIB_CHECK(sent.sends == Sends::kReverb && sent.effect && sent.effect->kind == ReverbKind::kReverb);
        }
    }
    for (const char* sha1 : kDelay)
    {
        for (const bool reverb : {false, true})
        {
            const Sent sent = RoutingOf(sha1, "", kArchiveEffects, reverb);
            XSFLIB_CHECK(sent.sends == Sends::kReverb && sent.effect && sent.effect->kind == ReverbKind::kEcho);
        }
    }
    for (const char* sha1 : kDry)
    {
        XSFLIB_CHECK(StaysDry(RoutingOf(sha1, "", kArchiveEffects)) &&
                     StaysDry(RoutingOf(sha1, "", kArchiveEffects, true)));
    }
}

// The note on another build of an archive of ntdlib's table. The first archive has a label of the archive of the Plaza,
// a game with starts. The second has a label of the archive of Luigi's Mansion, a game without starts. An archive
// without such a label gets no note.
void TestOtherBuildNote()
{
    namespace sar_files = ntdlib::testing::sar_files;
    const auto with_sound = [](const char* label)
    {
        sar_files::ArchiveSpec spec;
        spec.players = {{"PLAYER", 1}};
        spec.files = {{sar_files::Sequence(ntdlib::sar::Flavor::kCtr, {0xFF}, {{"Start", 0}}), "", false}};
        spec.sounds = {{.name = label, .file = 0}};
        return ntdlib::sar::SoundArchive::Load(sar_files::Archive(ntdlib::sar::Flavor::kCtr, spec), {});
    };

    constexpr std::string_view kOtherSha1 = "0000000000000000000000000000000000000000";

    const std::optional<std::string> plaza = citrusf2::OtherBuildNote(with_sound("BGM_PEACE_MAIN"), kOtherSha1);
    const std::optional<std::string> mansion = citrusf2::OtherBuildNote(with_sound("JA_SE_LUI_GET_HEART"), kOtherSha1);
    const std::optional<std::string> neither = citrusf2::OtherBuildNote(with_sound("BGM_ELSEWHERE"), kOtherSha1);

    XSFLIB_CHECK(plaza && plaza->ends_with("play without the game's effects and without the starts of its sounds"));
    XSFLIB_CHECK(mansion && mansion->ends_with("play without the game's effects"));
    XSFLIB_CHECK(!neither);
}

// Behind a wall of fire or poison, Find Mii II starts BGM_DEN2_Battle01 at a volume of 0.45 and a low-pass of -0.4. The
// state's start copies both. The tracks of the piece have no low-pass of their own. Each track then takes step 13 of
// the low-pass, 1600 Hz, and the SoundFont's fitted cutoff for it, with no resonance.
void TestWallLowPass()
{
    const std::vector<SequenceArrangement> arrangements =
        citrusf2::ArrangementsOf(kPlaza, "BGM_DEN2_Battle01", ntdlib::ctr::snd::kNoBank);
    const auto wall = std::ranges::find(arrangements, "_wall", &SequenceArrangement::suffix);
    XSFLIB_CHECK(wall != arrangements.end());
    if (wall == arrangements.end())
    {
        return;
    }

    ntdlib::sequence_export::PerformOptions perform;
    citrusf2::SetUpArrangement(*wall, perform);
    const ntdlib::sequence_export::Settings settings = ntdlib::sequence_export::CtrSettings();
    const int argument = ntdlib::sequence_export::LowPassArgument(0.0f, perform.lpf, settings);
    const ntdlib::sequence_export::SoundFontFilter filter =
        ToSoundFont(TrackFilters(argument, 0, 0, settings), settings);

    XSFLIB_CHECK(perform.volume == 0.45f && perform.lpf == -0.4f);
    XSFLIB_CHECK(filter.low_pass_hz == 1600);
    XSFLIB_CHECK(filter.cutoff == settings.filters->low_pass_cutoff[13] && filter.resonance == 0);
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestArchiveReverb();
        TestArchiveDelay();
        TestSoundTest();
        TestGameEffects();
        TestUnknownGames();
        TestTableArchives();
        TestOtherBuildNote();
        TestWallLowPass();
    };

    return xsflib::testing::RunTest("profiles", tests);
}
