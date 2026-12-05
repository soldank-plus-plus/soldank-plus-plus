export module Shared.Core.Types.TeamType;

export namespace Soldank
{
enum class TeamType : unsigned int
{
    None = 0,
    Alpha,
    Bravo,
    Charlie,
    Delta,
    Spectator,
};

constexpr bool IsAvailableTeam(TeamType team, unsigned int team_count)
{
    if (team == TeamType::Spectator) {
        return true;
    }
    if (team_count == 0) {
        return team == TeamType::None;
    }
    return team >= TeamType::Alpha && team <= TeamType::Delta &&
           static_cast<unsigned int>(team) <= team_count;
}
} // namespace Soldank
