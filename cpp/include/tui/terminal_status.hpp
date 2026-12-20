#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "core/types.hpp"
#include "utils/sparse_set.hpp"

namespace tui {
struct TerminalDimension {
    TerminalDimension(size_t char_width, size_t char_height) :
            char_width{char_width}, char_height{char_height} {}

    size_t char_width;
    size_t char_height;
};

class TerminalDimensionListener {
   public:
    // receive news on a new terminal size
    virtual void receive_terminal_size(TerminalDimension) = 0;
};

// forward declare
class TerminalDimensionToken;

class TerminalStatus {
   public:
    // Add a listener to the size of the terminal
    // Listeners will be updated with the new terminal size if the terminal resized
    // It will only check for updates at the start of each frame
    [[nodiscard]]
    TerminalDimensionToken add_dimension_listener(TerminalDimensionListener*);

    // Discard a dimension listener by its ID
    void remove_dimension_listener(utils::ID discarded);

    // Should be triggered at the start of each frame
    // Updates each listener with a new update
    // Also returns an optionally usable terminal dimension it emitted
    TerminalDimension publish_terminal_size();

    // Returns the number of listeners terminal status has
    size_t get_number_listeners() const;

    // Query the current terminal size without notifying listeners
    [[nodiscard]]
    TerminalDimension query_terminal_size();

   private:
    // check the dimension of the terminal
    [[nodiscard]]
    TerminalDimension get_terminal_dimension();

    // all the listeners for terminal size updates
    utils::SparseSet<TerminalDimensionListener*> listeners;
};

// A token that manages the lifecycle of subscription to the terminal
// Should only be issued by TerminalStatus
class TerminalDimensionToken {
   public:
    void operator=(const TerminalDimensionToken&) = delete;          // remove copy assignment
    TerminalDimensionToken(const TerminalDimensionToken&) = delete;  // remove copy construction
    TerminalDimensionToken& operator=(TerminalDimensionToken&&) = delete;  // remove move assignment

    TerminalDimensionToken(TerminalDimensionToken&& other) :
            publisher{other.publisher}, listener_id{other.listener_id} {
        // move construct and invalidate the old ID
        other.listener_id = std::nullopt;
    }

    ~TerminalDimensionToken() {
        if (listener_id.has_value()) {
            // this token is valid
            publisher.remove_dimension_listener(listener_id.value());
        }
    }

   private:
    friend class TerminalStatus;

    explicit TerminalDimensionToken(TerminalStatus& publisher, utils::ID listener_id) :
            publisher{publisher}, listener_id{listener_id} {}

    TerminalStatus& publisher;
    std::optional<utils::ID> listener_id;
};

};  // namespace tui
