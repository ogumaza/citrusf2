// SPDX-License-Identifier: MIT

// The profiles of games (see profiles.h).

#include "profiles.h"

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "ntdlib/ctr/snd/game_effects.h"
#include "ntdlib/ctr/snd/starting_tracks.h"
#include "ntdlib/sar/formats.h"
#include "ntdlib/sequence_export/ctr/cc91_effects.h"
#include "ntdlib/sequence_export/performance.h"
#include "ntdlib/sequence_export/settings.h"
#include "ntdlib/sequence_export/steps/reverb_times.h"

namespace citrusf2
{

namespace
{

using ntdlib::ctr::snd::ArchiveEffects;
using ntdlib::ctr::snd::SequenceArrangement;
using ntdlib::ctr::snd::SequenceStart;
using ntdlib::ctr::snd::SequenceVariable;

// Whether `state` differs from `start` only in the sends and the effect on the buses.
bool DiffersOnlyInEffects(const SequenceStart& state, const SequenceStart& start)
{
    SequenceStart with_effects = start;
    with_effects.fx_send = state.fx_send;
    with_effects.game_effect = state.game_effect;

    return state != start && state == with_effects;
}

// The SHA-1 of the archive of the Plaza's European system title. The archive of the Plaza's update v14.6.0 contains all
// its sounds, and citrusf2 has the starts of that archive.
constexpr std::string_view kPlazaSystemTitle = "c2550ce04d4c8c44e92c2d72682038616fbec658";

} // namespace

std::optional<std::string> OtherBuildNote(const ntdlib::sar::SoundArchive& archive, std::string_view archive_sha1)
{
    if (const ArchiveEffects* known = ntdlib::ctr::snd::FindOtherBuild(archive, archive_sha1))
    {
        // The build loses the starts too where the table has starts for the known build.
        const bool has_starts = ntdlib::ctr::snd::HasSequenceStarts(ntdlib::ctr::snd::ArchiveSha1Of(*known));
        return "looks like the sound archive of " + std::string(known->game) + " (" + known->build +
               "), but not that build; its conversions play without the game's effects" +
               (has_starts ? " and without the starts of its sounds" : "");
    }

    if (archive_sha1 == kPlazaSystemTitle)
    {
        return std::string(
            "looks like the sound archive of StreetPass Mii Plaza (update v14.6.0), but not the build "
            "that citrusf2 knows; a sequence that citrusf2 has no start for in this build plays every "
            "track");
    }

    return std::nullopt;
}

void SetUpStart(const SequenceStart& start, ntdlib::sequence_export::PerformOptions& perform,
                ntdlib::sequence_export::Settings& settings)
{
    perform.tracks = static_cast<uint16_t>(perform.tracks & ~(start.muted | start.silenced));
    perform.track_volumes = start.track_volumes;
    for (const SequenceVariable& variable : start.variables)
    {
        if (variable.index == SequenceVariable::kNone)
        {
            continue;
        }

        if (variable.frame == 0)
        {
            perform.variables[variable.index] = variable.value;
        }
        else
        {
            perform.changes.push_back({.frame = variable.frame, .index = variable.index, .value = variable.value});
        }
    }

    if (start.seed)
    {
        perform.seed = *start.seed;
        settings.random_steps_before_start = 0;
    }

    perform.tempo_ratio = start.tempo_ratio;
    perform.pitch = start.pitch;
    perform.volume = start.volume;
    perform.lpf = start.lpf;
    perform.banks = start.banks;
    perform.fx_sends[0] = start.fx_send[0];
    perform.fx_sends[1] = start.fx_send[1];
}

void SetUpArrangement(const SequenceArrangement& arrangement, ntdlib::sequence_export::PerformOptions& perform)
{
    if (arrangement.start.seed)
    {
        throw std::logic_error("an arrangement can't give the random generator's state");
    }

    // SetUpStart changes the settings only for a start that gives the generator's state.
    ntdlib::sequence_export::Settings settings;
    SetUpStart(arrangement.start, perform, settings);
}

std::vector<SequenceArrangement> ArrangementsOf(std::string_view archive_sha1, std::string_view sound,
                                                uint32_t first_bank)
{
    // A state of the banks takes the rest of the sound's start.
    const SequenceStart start = ntdlib::ctr::snd::StartingSequenceTracks(archive_sha1, sound);
    std::vector<SequenceArrangement> arrangements;
    for (const SequenceArrangement& arrangement : ntdlib::ctr::snd::SequenceArrangements(archive_sha1, sound))
    {
        if (!DiffersOnlyInEffects(arrangement.start, start))
        {
            arrangements.push_back(arrangement);
        }
    }

    for (const SequenceArrangement& banks : ntdlib::ctr::snd::BankArrangements(archive_sha1, first_bank))
    {
        SequenceArrangement arrangement = {.suffix = banks.suffix, .start = start};
        arrangement.start.banks = banks.start.banks;
        arrangements.push_back(arrangement);
    }

    return arrangements;
}

void SetUpSends(std::string_view archive_sha1, std::string_view sound, uint8_t game_effect,
                ntdlib::sequence_export::PerformOptions& perform, ntdlib::sequence_export::Settings& settings)
{
    using ntdlib::sequence_export::Cc91Effect;
    using ntdlib::sequence_export::Sends;

    const std::optional<Cc91Effect> effect =
        ntdlib::sequence_export::ctr::Cc91EffectOf(archive_sha1, sound, game_effect);
    if (!effect)
    {
        if (settings.sends == Sends::kReverb)
        {
            perform.cc91_effects[0] = Cc91Effect{.name = ntdlib::sequence_export::steps::kEffectOnBusA};
        }

        return;
    }

    if (effect->start_preset == 0)
    {
        settings.sends = Sends::kNone;

        return;
    }

    settings.sends = Sends::kReverb;
    perform.cc91_effects[0] = *effect;
}

} // namespace citrusf2
