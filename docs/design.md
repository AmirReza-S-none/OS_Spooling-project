# Job definition

Fields: id, state, duration_ms, t_submit, t_start, t_end
States: QUEUED -> RUNNING -> DONE | FAILED

Job content: sleep for duration_ms (simulated work).

Decisions:
- After restart, RUNNING jobs go back to QUEUED (sleep jobs are safe to re-run).
- Queue capacity: 64 (configurable).
- On-disk format: text file, one key=value per line.
