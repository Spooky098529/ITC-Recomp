#include "multiplayer/texts.h"

#include <algorithm>
#include <string>

#include "guest.h"

namespace multiplayer {

namespace {

constexpr std::u16string_view kServices[] = {u"TrueSkill", u"Xbox Live"};

constexpr bool NamesAService(std::u16string_view text) {
  return std::ranges::any_of(kServices, [&](std::u16string_view name) {
    return text.find(name) != std::u16string_view::npos;
  });
}

// None is longer than the original: it's written in its place.
// String 7524 (disconnected from Xbox Live) has its own where it's shown.
constexpr OwnText kTexts[] = {
    {44, u"Accessing the leaderboard."},
    {55, u"In order to continue you must connect to the server.\nWould you like to connect?"},
    {56, u"You can not join a battle on this server."},
    {57, u"Leaderboard access failed."},
    {257, u"Online"},
    {298, u"Battle"},
    {299, u"Time Attack"},
    {309, u"Leaderboard"},
    {332, u"My Rank"},
    {935, u"Battle another player over the internet."},
    {936, u"Race the course, register your time, and compete with other players."},
    {943, u"View the leaderboard."},
    {959, u"This is the leaderboard. LT: Jump to 1st place. Use D-Pad left and D-Pad Right to turn "
          u"pages. Y: Jump to your rank. RT: Jump to last place. LB: Move up 100 ranks. RB: Move "
          u"down 100 ranks."},
    {961, u"View the leaderboard."},
    {965, u"Choose the course of the leaderboard you wish to view, and whether or not to turn Other "
          u"Car on or off."},
    {966, u"This is the leaderboard. If it has a replay mark attached, use the A button to view it. "
          u"LT: Jump to 1st place. Use D-Pad Left and D-Pad Right to turn pages. Y: Jump to your "
          u"rank. RT: Jump to last place. LB: Move up 50 ranks. RB: Move down 50 ranks."},
    {981, u"You cannot invite another player during a Ranked Match."},
};
static_assert(std::ranges::none_of(kTexts, [](const OwnText& own) { return NamesAService(own.text); }));

}  // namespace

std::span<const OwnText> OwnTexts() { return kTexts; }

bool ReplaceText(uint32_t address, std::u16string_view ours) {
  constexpr size_t kLongest = 1024;
  std::u16string theirs;
  while (theirs.size() < kLongest) {
    const uint16_t unit = guest::LoadU16(address + 2 * uint32_t(theirs.size()));
    if (unit == 0) {
      break;
    }
    theirs.push_back(char16_t(unit));
  }
  if (!NamesAService(theirs) || ours.size() > theirs.size()) {
    return false;
  }
  for (size_t i = 0; i < theirs.size(); i++) {
    guest::StoreU16(address + 2 * uint32_t(i), i < ours.size() ? uint16_t(ours[i]) : 0);
  }
  return true;
}

}  // namespace multiplayer
