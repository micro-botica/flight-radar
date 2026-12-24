#pragma once

// Pure logic (no hardware, runs on a PC): the jobs of the background fetch
// task (issue #190). The UI loop asks for a job, the task runs the jobs one
// after the other, and the loop picks up the result. Each kind of job has
// one slot, so a kind is never asked twice while it is still waiting or
// running, and the task never runs two jobs at the same time.

#include <stdint.h>

namespace bgjobs {

// In the order the task picks them when several are waiting: the postcode
// first, because the radar and the weather wait for the location.
enum class Kind : uint8_t { Postcode, IpLocation, Weather };
constexpr int kKindCount = 3;

enum class Slot : uint8_t {
  Idle,     // Nothing asked
  Queued,   // Asked by the loop, not started yet
  Running,  // The task is fetching
  Done,     // The result waits for the loop
};

class Board {
 public:
  // Loop: ask for a job. False when this kind is still queued, running or
  // has a result that was not taken yet.
  bool request(Kind k) {
    Slot& s = slot(k);
    if (s != Slot::Idle) return false;
    s = Slot::Queued;
    return true;
  }

  // Loop: true from request() until the result is taken.
  bool busy(Kind k) const { return slots_[index(k)] != Slot::Idle; }

  // Loop: true once when the result of this kind is ready; the slot is free
  // again afterwards.
  bool take(Kind k) {
    Slot& s = slot(k);
    if (s != Slot::Done) return false;
    s = Slot::Idle;
    return true;
  }

  // Task: picks the next waiting job and marks it running. False when there
  // is none, or while another job is still running.
  bool start(Kind& out) {
    for (int i = 0; i < kKindCount; i++) {
      if (slots_[i] == Slot::Running) return false;
    }
    for (int i = 0; i < kKindCount; i++) {
      if (slots_[i] == Slot::Queued) {
        slots_[i] = Slot::Running;
        out = static_cast<Kind>(i);
        return true;
      }
    }
    return false;
  }

  // Task: the running job of this kind has its result.
  void finish(Kind k) {
    Slot& s = slot(k);
    if (s == Slot::Running) s = Slot::Done;
  }

  Slot state(Kind k) const { return slots_[index(k)]; }

 private:
  static int index(Kind k) { return static_cast<int>(k); }
  Slot& slot(Kind k) { return slots_[index(k)]; }

  Slot slots_[kKindCount] = {Slot::Idle, Slot::Idle, Slot::Idle};
};

}  // namespace bgjobs
