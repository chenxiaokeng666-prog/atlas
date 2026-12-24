#include "atlas/runtime/task_graph.hpp"

#include <algorithm>
#include <atomic>
#include <memory>

#include "atlas/core/error.hpp"
#include "atlas/runtime/task_group.hpp"

namespace atlas::runtime {

TaskGraph::NodeId TaskGraph::add_task(std::function<void()> fn, std::string name) {
  require(static_cast<bool>(fn), ErrorCode::invalid_argument,
          "TaskGraph::add_task: empty function");
  const NodeId id = nodes_.size();
  if (name.empty()) {
    name = "task" + std::to_string(id);
  }
  nodes_.push_back(Node{std::move(fn), std::move(name), {}, 0});
  return id;
}

void TaskGraph::check_id(NodeId id) const {
  require(id < nodes_.size(), ErrorCode::invalid_argument,
          "TaskGraph: unknown node id " + std::to_string(id));
}

void TaskGraph::add_dependency(NodeId before, NodeId after) {
  check_id(before);
  check_id(after);
  require(before != after, ErrorCode::invalid_argument,
          "TaskGraph: a node cannot depend on itself");
  nodes_[before].successors.push_back(after);
  ++nodes_[after].num_predecessors;
  ++num_edges_;
}

const std::string& TaskGraph::name(NodeId id) const {
  check_id(id);
  return nodes_[id].name;
}

const std::vector<TaskGraph::NodeId>& TaskGraph::successors(NodeId id) const {
  check_id(id);
  return nodes_[id].successors;
}

Result<std::vector<TaskGraph::NodeId>> TaskGraph::topological_order() const {
  std::vector<std::size_t> indegree(nodes_.size());
  std::vector<NodeId> order;
  order.reserve(nodes_.size());
  for (NodeId i = 0; i < nodes_.size(); ++i) {
    indegree[i] = nodes_[i].num_predecessors;
    if (indegree[i] == 0) {
      order.push_back(i);
    }
  }
  for (std::size_t head = 0; head < order.size(); ++head) {
    for (const NodeId s : nodes_[order[head]].successors) {
      if (--indegree[s] == 0) {
        order.push_back(s);
      }
    }
  }
  if (order.size() != nodes_.size()) {
    return Error{ErrorCode::cycle_detected, "TaskGraph contains a cycle (" +
                                                std::to_string(nodes_.size() - order.size()) +
                                                " nodes unreachable in topological order)"};
  }
  return order;
}

GraphRunReport TaskGraph::run(ThreadPool& pool) const {
  validate().throw_if_error();
  GraphRunReport report;
  report.nodes.resize(nodes_.size());
  if (nodes_.empty()) {
    return report;
  }

  const auto remaining = std::make_unique<std::atomic<std::size_t>[]>(nodes_.size());
  for (NodeId i = 0; i < nodes_.size(); ++i) {
    remaining[i].store(nodes_[i].num_predecessors, std::memory_order_relaxed);
  }

  const auto t0 = std::chrono::steady_clock::now();
  // Declared before the group so that it is destroyed after it: if launching a
  // root throws, ~TaskGroup waits for nodes that still call launch().
  std::function<void(NodeId)> launch;
  TaskGroup group(pool);
  launch = [&](NodeId id) {
    group.run([&, id] {
      NodeTiming& timing = report.nodes[id];
      timing.start = std::chrono::steady_clock::now() - t0;
      nodes_[id].fn();
      timing.end = std::chrono::steady_clock::now() - t0;
      timing.worker = pool.current_worker_index().value_or(NodeTiming::no_worker);
      timing.executed = true;
      for (const NodeId s : nodes_[id].successors) {
        // acq_rel: the last predecessor to finish publishes all predecessors'
        // writes to the successor.
        if (remaining[s].fetch_sub(1, std::memory_order_acq_rel) == 1) {
          launch(s);
        }
      }
    });
  };
  for (NodeId i = 0; i < nodes_.size(); ++i) {
    if (nodes_[i].num_predecessors == 0) {
      launch(i);
    }
  }
  group.wait();
  report.wall_time = std::chrono::steady_clock::now() - t0;
  report.nodes_executed = static_cast<std::size_t>(std::count_if(
      report.nodes.begin(), report.nodes.end(), [](const NodeTiming& t) { return t.executed; }));
  compute_critical_path(report);
  return report;
}

GraphRunReport TaskGraph::run_sequential() const {
  auto order = topological_order();
  const std::vector<NodeId>& ids = order.value();  // throws on cycle
  GraphRunReport report;
  report.nodes.resize(nodes_.size());
  const auto t0 = std::chrono::steady_clock::now();
  for (const NodeId id : ids) {
    NodeTiming& timing = report.nodes[id];
    timing.start = std::chrono::steady_clock::now() - t0;
    nodes_[id].fn();
    timing.end = std::chrono::steady_clock::now() - t0;
    timing.executed = true;
    ++report.nodes_executed;
  }
  report.wall_time = std::chrono::steady_clock::now() - t0;
  compute_critical_path(report);
  return report;
}

void TaskGraph::compute_critical_path(GraphRunReport& report) const {
  auto order = topological_order();
  if (!order) {
    return;
  }
  std::vector<std::chrono::nanoseconds> finish(nodes_.size(), std::chrono::nanoseconds{0});
  std::chrono::nanoseconds best{0};
  for (const NodeId id : order.value()) {
    const NodeTiming& t = report.nodes[id];
    const auto duration = t.executed ? t.end - t.start : std::chrono::nanoseconds{0};
    finish[id] += duration;  // finish[id] held the max over predecessors
    best = std::max(best, finish[id]);
    for (const NodeId s : nodes_[id].successors) {
      finish[s] = std::max(finish[s], finish[id]);
    }
  }
  report.critical_path = best;
}

}  // namespace atlas::runtime
