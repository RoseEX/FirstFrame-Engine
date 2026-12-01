#pragma once
#include "project/project.hpp"
#include <deque>
#include <utility>

namespace firstframe {
class EditHistory {
public:
    void reset(const Project& project) {
        current_ = project;
        past_.clear();
        future_.clear();
    }

    void record(const Project& project) {
        if (project == current_) return;
        if (past_.size() == 24) past_.pop_front();
        past_.push_back(std::move(current_));
        current_ = project;
        future_.clear();
    }

    bool can_undo() const { return !past_.empty(); }
    bool can_redo() const { return !future_.empty(); }
    void undo(Project& project) { navigate(project, past_, future_); }
    void redo(Project& project) { navigate(project, future_, past_); }

private:
    void navigate(Project& project, std::deque<Project>& from, std::deque<Project>& to) {
        if (from.empty()) return;
        to.push_back(std::move(current_));
        current_ = std::move(from.back());
        from.pop_back();
        project = current_;
    }
    Project current_;
    std::deque<Project> past_, future_;
};
}
