#include "stream_pairs.hpp"
#include "visibility_policy.hpp"

#include <algorithm>
#include <functional>

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace
{
using TestFunction = void (*)();

struct TestCase
{
    char const* name;
    TestFunction function;
};

std::vector<TestCase>& testCases()
{
    static std::vector<TestCase> cases;
    return cases;
}

class TestRegistration
{
public:
    TestRegistration(char const* name, TestFunction function)
    {
        testCases().push_back({ name, function });
    }
};

bool currentTestPassed = true;

void require(bool condition, char const* expression, char const* file, int line)
{
    if (!condition)
    {
        currentTestPassed = false;
        std::cerr << file << ':' << line << ": REQUIRE(" << expression << ") failed\n";
    }
}
}

#define INVIS_TEST_JOIN_IMPL(left, right) left##right
#define INVIS_TEST_JOIN(left, right) INVIS_TEST_JOIN_IMPL(left, right)
#define TEST_CASE(name) \
    static void INVIS_TEST_JOIN(testCase_, __LINE__)(); \
    static TestRegistration INVIS_TEST_JOIN(testRegistration_, __LINE__)( \
        #name, INVIS_TEST_JOIN(testCase_, __LINE__)); \
    static void INVIS_TEST_JOIN(testCase_, __LINE__)()
#define REQUIRE(condition) require((condition), #condition, __FILE__, __LINE__)

TEST_CASE(hidden_target_is_not_visible_to_a_different_viewer)
{
    invis::VisibilityPolicy policy;
    REQUIRE(policy.setHidden(7, true));
    REQUIRE(policy.blocksViewerFromTarget(12, 7));
    REQUIRE(!policy.blocksViewerFromTarget(7, 7));
}

TEST_CASE(out_of_range_player_ids_are_rejected_without_creating_hidden_state)
{
    constexpr std::uint16_t outOfRangePlayerId = 1000;

    invis::VisibilityPolicy policy;
    REQUIRE(!policy.setHidden(outOfRangePlayerId, true));
    REQUIRE(!policy.isHidden(outOfRangePlayerId));
    REQUIRE(!policy.blocksViewerFromTarget(0, outOfRangePlayerId));
    REQUIRE(!policy.blocksViewerFromTarget(outOfRangePlayerId, 0));

    policy.clearPlayer(outOfRangePlayerId);
    REQUIRE(policy.setHidden(999, true));
    REQUIRE(policy.isHidden(999));
}

TEST_CASE(set_hidden_is_idempotent_for_enable_and_disable)
{
    invis::VisibilityPolicy policy;

    REQUIRE(policy.setHidden(42, true));
    REQUIRE(policy.isHidden(42));
    REQUIRE(policy.setHidden(42, true));
    REQUIRE(policy.isHidden(42));

    REQUIRE(policy.setHidden(42, false));
    REQUIRE(!policy.isHidden(42));
    REQUIRE(policy.setHidden(42, false));
    REQUIRE(!policy.isHidden(42));
}

TEST_CASE(each_hidden_player_is_hidden_from_the_other)
{
    invis::VisibilityPolicy policy;

    REQUIRE(policy.setHidden(7, true));
    REQUIRE(policy.setHidden(11, true));
    REQUIRE(policy.blocksViewerFromTarget(7, 11));
    REQUIRE(policy.blocksViewerFromTarget(11, 7));

    REQUIRE(policy.setHidden(7, false));
    REQUIRE(!policy.blocksViewerFromTarget(11, 7));
    REQUIRE(policy.blocksViewerFromTarget(7, 11));
}

TEST_CASE(clear_player_removes_hidden_state_before_player_id_reuse)
{
    invis::VisibilityPolicy policy;

    REQUIRE(policy.setHidden(512, true));
    REQUIRE(policy.blocksViewerFromTarget(1, 512));

    policy.clearPlayer(512);
    REQUIRE(!policy.isHidden(512));
    REQUIRE(!policy.blocksViewerFromTarget(1, 512));
}

namespace
{
struct Player
{
    int id;
    std::vector<Player*> viewers {};
    int outs {};
    int ins {};
    std::function<void()> onOut {};
    std::function<void()> onIn {};

    int getID() const { return id; }
    const auto& streamedForPlayers() const { return viewers; }
    bool isStreamedInForPlayer(Player& other) const
    {
        return std::find(viewers.begin(), viewers.end(), &other) != viewers.end();
    }
    void streamOutForPlayer(Player& other)
    {
        ++outs;
        viewers.erase(std::find(viewers.begin(), viewers.end(), &other));
        if (onOut)
        {
            onOut();
        }
    }
    void streamInForPlayer(Player& other)
    {
        ++ins;
        viewers.push_back(&other);
        if (onIn)
        {
            onIn();
        }
    }
};

struct Pool
{
    Player target { 0 };
    Player first { 1 };
    Player second { 2 };
    invis::PlayerSessions sessions;
    Player* get(int id) { return id == 0 ? &target : (id == 1 ? &first : &second); }
    void refresh() { invis::recreateStreamPairs(*this, target, sessions); }
};
}

TEST_CASE(self_is_never_streamed_out_even_when_alone)
{
    Pool pool;
    pool.target.viewers = { &pool.target };
    pool.refresh();
    REQUIRE(pool.target.outs == 0);
    REQUIRE(pool.target.ins == 0);

    pool.target.viewers.push_back(&pool.first);
    pool.refresh();
    REQUIRE(pool.target.outs == 1);
    REQUIRE(pool.target.ins == 1);
    REQUIRE(pool.target.isStreamedInForPlayer(pool.target));
}

TEST_CASE(recycled_viewer_is_not_readded_and_other_viewers_are_refreshed)
{
    Pool pool;
    pool.target.viewers = { &pool.first, &pool.second };
    pool.target.onOut = [&pool]() { pool.sessions.invalidate(1); };
    pool.refresh();
    REQUIRE(pool.target.outs == 2);
    REQUIRE(pool.target.ins == 1);
    REQUIRE(!pool.target.isStreamedInForPlayer(pool.first));
    REQUIRE(pool.target.isStreamedInForPlayer(pool.second));
}

TEST_CASE(recycled_target_stops_the_loop_after_either_callback)
{
    for (bool duringOut : { true, false })
    {
        Pool pool;
        pool.target.viewers = { &pool.first, &pool.second };
        auto& callback = duringOut ? pool.target.onOut : pool.target.onIn;
        callback = [&pool]() { pool.sessions.invalidate(0); };
        pool.refresh();
        REQUIRE(pool.target.outs == 1);
        REQUIRE(pool.target.ins == (duringOut ? 0 : 1));
    }
}

TEST_CASE(count_tracks_distinct_hidden_players_across_id_reuse)
{
    invis::VisibilityPolicy policy;
    REQUIRE(!policy.hasHiddenPlayers());
    policy.setHidden(0, true);
    policy.setHidden(0, true);
    policy.setHidden(999, true);
    policy.clearPlayer(0);
    policy.clearPlayer(0);
    REQUIRE(policy.hasHiddenPlayers());
    policy.clearPlayer(999);
    REQUIRE(!policy.hasHiddenPlayers());
}

int main()
{
    for (const TestCase& testCase : testCases())
    {
        currentTestPassed = true;
        testCase.function();

        if (!currentTestPassed)
        {
            std::cerr << "Test case failed: " << testCase.name << '\n';
            return EXIT_FAILURE;
        }
    }

    return EXIT_SUCCESS;
}
