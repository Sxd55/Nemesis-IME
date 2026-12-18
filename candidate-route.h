#pragma once
#include <cstdint>

// The host owns this epoch, independently of each TIP's local candidate session.
// A stale DOM event cannot be retargeted when another application takes over.
struct CandidateRouteState {
    std::uintptr_t owner = 0;
    std::uint32_t session = 0;
    std::uint32_t epoch = 0;
    bool visible = false;

    void Advance() { if (++epoch == 0) ++epoch; }
    void Show(std::uintptr_t sender, std::uint32_t candidateSession) {
        owner = sender;
        session = candidateSession;
        visible = true;
        Advance();
    }
    bool Accept(std::uint32_t candidateSession, std::uint32_t hostEpoch) const {
        return visible && owner != 0 && session != 0 &&
               candidateSession == session && hostEpoch == epoch;
    }
    bool Hide(std::uintptr_t sender) {
        if (sender != owner) return false;
        visible = false;
        owner = 0;
        session = 0;
        Advance();
        return true;
    }
};
