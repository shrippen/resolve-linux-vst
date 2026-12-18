// Ein eigener Thread besitzt das Polster, denn CUDA gibt Speicher nur in dem Zusammenhang frei, in dem
// er belegt wurde, und der Encoder läuft in einem anderen:
//
//   Encoder ── giveBallast ──► Thread: Stücke freigeben ──► Encoder geht weiter
//                                 │  danach Ruhe, dann wieder füllen
#include "vram_ballast.h"

#include "vram_rule.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

constexpr std::chrono::milliseconds kStep(20); // zwischen zwei Versuchen zu füllen: Was frei wird, belegt Resolve gleich wieder
constexpr std::chrono::seconds kQuiet(1);      // gemessen holt der Encoder 0,9 s lang Puffer

class Ballast {
public:
    Ballast(const BallastCard &card, int device) : card_(card), device_(device) {}

    size_t give(size_t size)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        const size_t before = given_;
        wanted_ += std::min(size, held());
        wake_.notify_all();
        done_.wait(lock, [&] { return wanted_ == 0; });
        return given_ - before;
    }

    size_t missing() const
    {
        return missing_;
    }

    void run()
    {
        if (!card_.use(device_)) {
            return;
        }

        std::unique_lock<std::mutex> lock(mutex_);
        for (;;) {
            if (wanted_ > 0) {
                release();
            } else if (Clock::now() - lastUse_ >= kQuiet) {
                fill();
            }
            missing_ = size_ - std::min(size_, held());
            wake_.wait_for(lock, kStep, [&] { return wanted_ > 0; });
        }
    }

private:
    size_t held() const
    {
        return chunks_.size() * kBallastChunk;
    }

    void release()
    {
        while (wanted_ > 0 && !chunks_.empty()) {
            card_.give(chunks_.back());
            chunks_.pop_back();
            given_ += kBallastChunk;
            wanted_ -= std::min(wanted_, kBallastChunk);
        }
        wanted_ = 0;
        lastUse_ = Clock::now();
        done_.notify_all();
    }

    void fill()
    {
        size_t free = 0, total = 0;
        while (card_.memory(&free, &total)) {
            size_ = ballastSize(total);
            if (held() + kBallastChunk > size_ || free < kBallastChunk + kRoomBase + card_.keep()) {
                return;
            }
            void *const chunk = card_.take(kBallastChunk);
            if (!chunk) {
                return;
            }
            chunks_.push_back(chunk);
        }
    }

    const BallastCard card_;
    const int device_;
    std::mutex mutex_;
    std::condition_variable wake_, done_;
    std::vector<void *> chunks_;
    size_t size_ = 0, wanted_ = 0, given_ = 0;
    std::atomic<size_t> missing_{0};
    Clock::time_point lastUse_ = Clock::now() - kQuiet;
};

// Lebt bis zum Ende des Programms: Beim Beenden ist CUDA vielleicht schon weg.
std::atomic<Ballast *> gBallast{nullptr};

} // namespace

void startBallast(const BallastCard &card, int device)
{
    static std::once_flag once;
    std::call_once(once, [&] {
        Ballast *const ballast = new Ballast(card, device);
        gBallast = ballast;
        std::thread([ballast] { ballast->run(); }).detach();
    });
}

size_t giveBallast(size_t size)
{
    Ballast *const ballast = gBallast;
    return ballast ? ballast->give(size) : 0;
}

size_t missingBallast()
{
    const Ballast *const ballast = gBallast;
    return ballast ? ballast->missing() : 0;
}
