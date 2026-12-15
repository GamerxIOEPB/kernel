## What M52 does not do

M52 adds bounded trace-pc collection and a regression report, not a proof of
test adequacy. It does not claim exhaustive path coverage, MC/DC, branch
coverage of indirect jumps or call/return edges, user-space coverage, timing-
neutral instrumentation, or that every instrumented block fits in the bounded
per-CPU tables. Coverage reflects only the self-test paths that executed in
the recorded build, and evictions are reported rather than hidden. The
baseline gate compares that recorded run with a later run; it is not a
universal percentage target. The coverage build adds no syscall, no Limine
module, and no persistent on-disk profile.
