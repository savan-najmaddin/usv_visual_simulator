//
// Created by amadeus on 12/8/26.
//

#ifndef PATH_PLANNER_MAILBOX_HPP
#define PATH_PLANNER_MAILBOX_HPP

template <typename T>
class Mailbox {
public:
    void set(T value) {                    // receiver thread: overwrite with the newest
        std::lock_guard<std::mutex> lock(mutex_);
        value_ = std::move(value);
        hasValue_ = true;
    }

    std::optional<T> latest() const {      // render loop: take the newest (or nothing yet)
        std::lock_guard<std::mutex> lock(mutex_);
        if (!hasValue_) return std::nullopt;
        return value_;
    }

private:
    mutable std::mutex mutex_;
    T value_{};
    bool hasValue_ = false;
};



#endif //PATH_PLANNER_MAILBOX_HPP
