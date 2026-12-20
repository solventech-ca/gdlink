extends RefCounted
# Timing budgets for the performance tests in tests/perf/. Timings depend on the machine and on what else runs at the
# same time (other builds, a second test run, a shared CI runner), so one budget is two lines:
#  - over the budget: the test passes but prints "[PERF WARN]" (the suite's perf step reports WARN);
#  - over HARD_FACTOR x the budget: the test fails - that size of slowdown is a real regression, not noise.
# These tests are not in tests/unit, so they never decide whether a pull request's unit tests are green.

const HARD_FACTOR := 2.0

static func within(test: GutTest, value: float, budget: float, label: String) -> void:
	if value > budget:
		test.gut.p("[PERF WARN] %s: %.3f is over the budget %.3f (fails above %.3f)" % [label, value, budget, budget * HARD_FACTOR])
	test.assert_lt(value, budget * HARD_FACTOR, "%s: %.3f within %.0fx the budget %.3f" % [label, value, HARD_FACTOR, budget])
