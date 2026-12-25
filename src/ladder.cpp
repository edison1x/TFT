#include "ladder.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <random>
#include <set>
#include <stdexcept>

namespace {

using Clock = std::chrono::steady_clock;

/** Compares boards: more active traits first, then lower cost. */
struct Score {
    int traits = -1;
    int cost = 0;
    bool betterThan(const Score& other) const {
        return traits != other.traits ? traits > other.traits : cost < other.cost;
    }
};

/** Searches for the best board of at most `limit_` champions. */
class Search {
public:
    Search(const SetInfo& set, const LadderQuery& query, const std::vector<int>& pool, int limit)
        : set_(set), pool_(pool), limit_(limit), natural_(set.traits.size(), 0),
          emblems_(set.traits.size(), 0) {
        for (int t : query.emblems) ++emblems_[t];
        for (std::size_t t = 0; t < set.traits.size(); ++t)
            if (!set.traits[t].unique && set.traits[t].activation > 0)
                counted_.push_back(static_cast<int>(t));
        for (int c : query.mustInclude) add(c);
        required_ = board_.size();
        consider();
    }

    /** Offers a known board, such as the answer for a smaller size. */
    void offer(const std::vector<int>& champions) {
        while (board_.size() > required_) removeLast();
        for (int c : champions)
            if (std::find(board_.begin(), board_.end(), c) == board_.end()) add(c);
        consider();
        while (board_.size() > required_) removeLast();
    }

    /**
     * Improves random boards by swapping one champion at a time. It proves
     * nothing, but a good early answer lets branch and bound discard much more.
     */
    void localSearch(int restarts, Clock::time_point deadline) {
        const std::size_t size = std::min(static_cast<std::size_t>(limit_), required_ + pool_.size());
        if (size == required_) return;
        std::mt19937 rng(7);  // fixed seed: the same question gives the same answer
        for (int r = 0; r < restarts && Clock::now() < deadline; ++r) {
            std::vector<int> order = pool_;
            for (std::size_t i = order.size(); i > 1; --i) std::swap(order[i - 1], order[rng() % i]);
            while (board_.size() < size) add(order[board_.size() - required_]);

            double current = smoothScore();
            for (bool improved = true; improved;) {
                improved = false;
                for (std::size_t slot = required_; slot < board_.size(); ++slot)
                    for (int candidate : pool_) {
                        if (std::find(board_.begin(), board_.end(), candidate) != board_.end()) continue;
                        const int old = board_[slot];
                        replace(slot, candidate);
                        const double score = smoothScore();
                        if (score > current + 1e-9) {
                            current = score;
                            improved = true;
                        } else {
                            replace(slot, old);
                        }
                    }
            }
            consider();
            while (board_.size() > required_) removeLast();
        }
    }

    /** Runs branch and bound: first on the trait count, then on the cost. */
    void prove(Clock::time_point deadline) {
        deadline_ = deadline;
        costPhase_ = false;
        explore(pool_);
        traitsProven_ = !timedOut_;
        if (timedOut_) return;
        costPhase_ = true;
        explore(pool_);
        costProven_ = !timedOut_;
    }

    LadderBoard result() const {
        LadderBoard r;
        r.size = limit_;
        r.champions = best_;
        r.cost = bestScore_.cost;
        r.traitsProven = traitsProven_;
        r.costProven = costProven_;
        return r;
    }

private:
    void count(int champion, int change) {
        for (int t : set_.champions[champion].traits) natural_[t] += change;
        cost_ += change * set_.champions[champion].cost;
    }
    void add(int champion) { board_.push_back(champion); count(champion, 1); }
    void removeLast() { count(board_.back(), -1); board_.pop_back(); }
    void replace(std::size_t slot, int champion) {
        count(board_[slot], -1);
        board_[slot] = champion;
        count(champion, 1);
    }

    /** @return the trait's count, including emblems that have a holder. */
    int total(int t) const {
        return natural_[t] + std::min(emblems_[t], static_cast<int>(board_.size()) - natural_[t]);
    }

    /** Records the current board if it is the best so far. */
    void consider() {
        Score score{0, cost_};
        for (int t : counted_)
            if (total(t) >= set_.traits[t].activation) ++score.traits;
        if (score.betterThan(bestScore_)) {
            bestScore_ = score;
            best_ = board_;
        }
    }

    /** Active traits, plus a little for partly filled ones, minus a little for cost. */
    double smoothScore() const {
        double score = -0.0001 * cost_;
        for (int t : counted_) {
            const double filled = std::min(1.0, double(total(t)) / set_.traits[t].activation);
            score += filled >= 1.0 ? 1.0 : 0.1 * filled;
        }
        return score;
    }

    /**
     * Explores every board that extends the current one with champions from
     * `available`, skipping branches that cannot improve on the best board.
     *
     * Upper bound. Let k slots be free and let need(t) be the units trait t is
     * still missing, assuming all its emblems can be used. Adding a set X with
     * |X| <= k activates t only if at least need(t) members of X have t, so
     *     newly active <= sum over t of |{c in X with t}| / need(t)
     *                   = sum over c in X of w(c),   w(c) = sum of 1/need(t)
     * over the inactive traits t of c with need(t) <= k. Therefore the k largest
     * weights w(c) bound the gain.
     */
    void explore(const std::vector<int>& available) {
        if ((++nodes_ & 127) == 0 && Clock::now() >= deadline_) timedOut_ = true;
        if (timedOut_) return;
        consider();
        const int free = limit_ - static_cast<int>(board_.size());
        if (free == 0 || available.empty()) return;

        int active = 0;
        std::vector<double> gain(set_.traits.size(), 0.0);  // 1/need(t), or 0
        for (int t : counted_) {
            const int need = set_.traits[t].activation - natural_[t] - emblems_[t];
            if (need <= 0) ++active;
            else if (need <= free) gain[t] = 1.0 / need;
        }
        std::vector<std::pair<double, int>> weighted;
        for (int c : available) {
            double w = 0;
            for (int t : set_.champions[c].traits) w += gain[t];
            weighted.push_back({w, c});
        }
        // Most promising first; cheaper first when tied.
        std::sort(weighted.begin(), weighted.end(), [this](const auto& a, const auto& b) {
            if (a.first != b.first) return a.first > b.first;
            const int costA = set_.champions[a.second].cost, costB = set_.champions[b.second].cost;
            return costA != costB ? costA < costB : a.second < b.second;
        });
        // cheapest[i] = lowest cost among weighted[i...].
        std::vector<int> cheapest(weighted.size() + 1, std::numeric_limits<int>::max() / 2);
        for (std::size_t i = weighted.size(); i-- > 0;)
            cheapest[i] = std::min(cheapest[i + 1], set_.champions[weighted[i].second].cost);

        // Branch i adds weighted[i] and never uses the ones before it again, so
        // each board is visited once.
        for (std::size_t i = 0; i < weighted.size(); ++i) {
            double gainBound = 0;
            for (std::size_t j = i; j < weighted.size() && j < i + static_cast<std::size_t>(free); ++j)
                gainBound += weighted[j].first;
            const int bound = active + static_cast<int>(std::floor(gainBound + 1e-9));
            if (bound < bestScore_.traits) return;  // later branches have smaller bounds
            if (bound == bestScore_.traits &&
                (!costPhase_ || cost_ + cheapest[i] >= bestScore_.cost)) return;

            std::vector<int> rest;
            rest.reserve(weighted.size() - i - 1);
            for (std::size_t j = i + 1; j < weighted.size(); ++j) rest.push_back(weighted[j].second);
            add(weighted[i].second);
            explore(rest);
            removeLast();
            if (timedOut_) return;
        }
    }

    const SetInfo& set_;
    const std::vector<int>& pool_;
    int limit_;
    std::vector<int> natural_, emblems_;  // per trait
    std::vector<int> counted_;            // traits that count towards the ladder
    std::vector<int> board_;              // required champions come first
    std::size_t required_ = 0;
    int cost_ = 0;

    Score bestScore_;
    std::vector<int> best_;
    Clock::time_point deadline_;
    unsigned nodes_ = 0;
    bool costPhase_ = false, timedOut_ = false, traitsProven_ = false, costProven_ = false;
};

}  // namespace

std::vector<int> activeTraits(const SetInfo& set, const std::vector<int>& champions,
                              const std::vector<int>& emblems) {
    std::vector<int> result;
    for (std::size_t i = 0; i < set.traits.size(); ++i) {
        const int t = static_cast<int>(i);
        if (set.traits[i].unique || set.traits[i].activation == 0) continue;
        int natural = 0;
        for (int c : champions) {
            const std::vector<int>& traits = set.champions[c].traits;
            natural += static_cast<int>(std::count(traits.begin(), traits.end(), t));
        }
        const int spare = static_cast<int>(champions.size()) - natural;
        const int held = std::min(static_cast<int>(std::count(emblems.begin(), emblems.end(), t)), spare);
        if (natural + held >= set.traits[i].activation) result.push_back(t);
    }
    return result;
}

std::vector<LadderBoard> solveLadder(const SetInfo& set, const LadderQuery& query,
                                     std::chrono::milliseconds timeLimit) {
    const std::set<int> required(query.mustInclude.begin(), query.mustInclude.end());
    if (required.size() != query.mustInclude.size())
        throw std::invalid_argument("The same champion is required twice.");
    if (static_cast<int>(required.size()) > query.maxChampions)
        throw std::invalid_argument("More champions are required than fit on the board.");
    if (static_cast<int>(query.emblems.size()) > kMaxEmblems)
        throw std::invalid_argument("At most 3 emblems are supported.");
    for (int c : query.mustInclude)
        if (c < 0 || c >= static_cast<int>(set.champions.size()))
            throw std::invalid_argument("Unknown champion.");
    for (int t : query.emblems)
        if (t < 0 || t >= static_cast<int>(set.traits.size()))
            throw std::invalid_argument("Unknown trait.");

    std::vector<int> pool;
    for (std::size_t c = 0; c < set.champions.size(); ++c)
        if (set.champions[c].cost <= query.maxCost && !required.count(static_cast<int>(c)))
            pool.push_back(static_cast<int>(c));

    std::vector<LadderBoard> results;
    const Clock::time_point end = Clock::now() + timeLimit;
    for (int size = std::max(1, static_cast<int>(required.size())); size <= query.maxChampions; ++size) {
        // Split the time left evenly. Small sizes finish early and pass on theirs.
        const int sizesLeft = query.maxChampions - size + 1;
        const Clock::time_point deadline = Clock::now() + (end - Clock::now()) / sizesLeft;
        Search search(set, query, pool, size);
        if (!results.empty()) search.offer(results.back().champions);
        search.localSearch(60, Clock::now() + (deadline - Clock::now()) / 2);
        search.prove(deadline);
        LadderBoard board = search.result();
        board.activeTraits = activeTraits(set, board.champions, query.emblems);
        results.push_back(board);
    }
    return results;
}
