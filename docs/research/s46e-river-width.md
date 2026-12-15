# How wide rivers are for their discharge

Research for S46e, 2026-12-15, by a subagent of the plan session. Neither the planner nor a human has checked it against the sources. The rule built from it is WIDTH LAW in `src/core/view3d.hpp`: `w = 7.2 Q^0.5`, w in m, Q the mean annual discharge in m³/s.

| Source | Law (SI) | Discharge | Range | Read |
|---|---|---|---|---|
| Leopold & Maddock 1953, USGS PP 252 | b = 0.5, f = 0.4, m = 0.1 (exponents of width, depth and velocity); no general a; two examples give a = 6.3 (humid) and 14.3 (Great Plains) | mean annual | about 1 to 1000 m³/s | full text |
| Moody & Troutman 2002, ESPL 27 | w = 7.2 Q^(0.5±0.02); d = 0.27 Q^0.3 as quoted | not confirmed; applied to mean annual by Allen & Pavelsky 2015 | "five orders of magnitude" | abstract and two secondary quotes only (paywalled) |
| Frasson et al. 2019, GRL | tests Moody & Troutman against Landsat widths: fits the medians at 100 to 5000 m³/s, typically -35 to +81 % | mean annual, modelled | rivers wider than 90 m | full text |
| Miller et al. 2014, HESS | w = 13.4 Q^0.46 | mean annual | Mississippi, above 10 m³/s, wider than 30 m; overestimates below | full text |
| Dunne & Jerolmack 2020; Erikson et al. 2024 | no fitted width law usable here | bankfull; mean annual | | full text |
| Emmett 1975, USGS PP 870-A | mean Q ≈ 0.25 bankfull Q, one region | | | passages |

What this supports:

- The exponent 0.5 was read in its primary source. The coefficient 7.2 was read only as others quote it, and is tested in a paper read in full.
- No source fits streams below about 1 m³/s, where most rivers on our maps are: there the law is an extrapolation.
- Real rivers scatter by about a factor of 2 around it.
- The width is the water's at mean flow, not the bankfull channel's, which S47 has to keep apart.
- For S47's depth law: the quoted exponent 0.3 may be a misprint for 0.39. Check the original first.
