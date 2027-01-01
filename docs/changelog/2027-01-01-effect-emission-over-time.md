## Engine 0.9.110: effects that emit over time (2027-01-01)

- MkFx 0.18.0 in the engine: an emitter has `rateOverTime` (a curve over its duration that `rate` is multiplied by), and a burst can come again (`bursts 0.2 10 every 0.1 x5`) and by chance (`50%`). Effects without them look and behave as before; view side only, the simulation and replays are unaffected. An older engine reports the new lines and skips them (a `bursts` line with `every` or `%` is skipped whole).
