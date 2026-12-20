# Which rivers braid, and how wide and how many their threads are

Research for S47a, 2026-12-20, by a subagent of the plan session. Neither the planner nor a human has checked it against the sources, except the conversion of Leopold & Wolman's line to SI, which the planner worked out again. Nothing is built from it: S47a waits (`IMPLEMENTATION.md`, S47a; `PLAN.md`, decision log, 2026-12-20). The texts that could be fetched are in `out/s47a/sources/` (not committed). Wiley, SAGE and ScienceDirect refused fetches, so many papers were read only as abstracts or as others quote them; the last column says which.

Where a unit is marked "inferred", the text that was read gives the equation without units.

## Which rivers braid

| Source | Line: braided above it | Discharge | Range | Read |
|---|---|---|---|---|
| Leopold & Wolman 1957, USGS PP 282-B | `S = 0.06 Q^-0.44`, Q in cfs; in SI `S = 0.0125 Q^-0.44` (35.3147^-0.44 = 0.2084) | bankfull, estimated | about 60 sections, Q 3 to 60 000 m³/s, S 0.00006 to 0.04; about 12 braided points, the smallest near 11 m³/s | full text (scan); the figure's points read off the page |
| Ferguson 1987 | `S = 0.0049 Q^-0.21 D50^0.52` (D50 in mm, inferred) | not given | | as quoted in Ashmore 2022 |
| van den Berg 1995, reworked by Chew & Ashmore 2001 | `S = 0.272 Q^-0.5 D50^0.42` (D50 in m, inferred) | bankfull or mean annual flood | 228 sites, Q above 10 m³/s, D50 0.1 to 100 mm (from a search result) | as quoted in Ashmore 2022 |
| Alabyan & Chalov 1998 | braiding begins at a total stream power `rho g Q S` of 4 kW/m and prevails above 15 kW/m; for D50 of 20 to 100 mm most braided rivers have 10 kW/m or more | formative | | as quoted in Ashmore 2022 |
| Ashmore 2022, Treatise on Geomorphology | bars stop forming near S = 0.02 to 0.025: an upper limit | | | sections 2.1 to 3.6 in full (author's manuscript) |
| Parker 1976 | braided where width / depth is about Froude number / slope | | needs width and depth | as quoted in Métivier et al. 2017 |
| Millar 2000; Eaton, Millar & Davidson 2010; Kleinhans & van den Berg 2011; Candel et al. 2021 | need bank strength, grain size or the banks' silt and clay | bankfull or mean annual flood | | abstracts only; equations not obtained |
| Carson 1984; Lewin & Brewer 2001 | | | | not obtained |

What the critics say of a line of slope against discharge (Ashmore 2022; Candel's thesis, chapter 5, in part):

- The slope should be the valley's, since a channel's slope and width follow from its pattern. Our slope, the drop from a cell to its receiver, is nearer the valley's.
- Grain size raises the line, and strong or overgrown banks raise it further. Leopold & Wolman's has neither, and they say themselves that a diagram of two variables cannot describe every case.
- The change from one pattern to the other is gradual.
- Leopold & Wolman's line is the most permissive of those found. The lines with a grain size leave next to no braided river below a bankfull flow of about 10 m³/s.

Thresholds for some bankfull flows, D50 = 40 mm (the subagent's arithmetic from the lines above):

| Bankfull Q, m³/s | Leopold & Wolman | van den Berg | Ferguson | 4 kW/m | 10 kW/m |
|---|---|---|---|---|---|
| 1 | 0.0125 | 0.070 | 0.033 | 0.41 | 1.0 |
| 10 | 0.0045 | 0.022 | 0.021 | 0.041 | 0.10 |
| 100 | 0.0016 | 0.0070 | 0.013 | 0.0041 | 0.010 |

## Mean flow to bankfull flow

Emmett 1975 (USGS PP 870-A, upper Salmon River, Idaho; the sections on the ratio read): mean annual discharge is 0.25 of bankfull discharge, 0.20 for small drainage areas to 0.27 for large ones. One region with snowmelt floods; no range across climates was obtained. `docs/research/s46e-river-width.md` has the same figure.

## The bed, the threads and their sizes

| Question | What was found | Source | Read |
|---|---|---|---|
| Width of a braided river | 2 to 3 times that of a single channel at the same discharge | Ashmore 2022 | full sections |
| | total wetted width `W = 0.0098 P^0.77 D50^-0.70`, P the total stream power (W/m and m, inferred) | Ashmore 2001 | as quoted in Ashmore 2022 |
| | at one place wetted width grows nearly in proportion to discharge (exponent 0.98 to 1.05, Sunwapta River) | Ashmore & Sauks 2006 | abstract; as quoted in Eaton 2013 |
| | the part of the bed that moves is 15 to 40 % of the wetted width | Bertoldi et al. 2026 | abstract |
| Room a river needs | a corridor of at least about 3 bankfull widths; braided reaches in Canterbury are wider than 3, wandering ones about 2 | Bertoldi et al. 2026 | abstract |
| | over 50 m of width, a 64 % chance of braiding; under it, 95 % a single channel; from 350 m, 95 % braided (Canterbury, mean annual floods of under 100 to over 1200 m³/s) | Barlow & Ashmore 2024 | abstract, methods, parts of the discussion |
| A single thread | threads of braided and of meandering rivers have the same width and depth for their discharge: `W = 9.4 Q^0.32` and `H = 0.23 Q^0.44` at d50 = 13 mm (the subagent's arithmetic from the dimensionless fit); discharge as measured in the high-flow season, 0.002 to 51 m³/s | Métivier et al. 2016, Bayanbulak | full text |
| | the same on sand, width exponents 0.53 to 0.66 | Gaurav et al. 2015, 2017 | in part |
| How many threads | more with the product of discharge and slope, fewer with more variable flow | Howard et al. 1970 | abstract |
| | of all channels, 0.3 to 0.8 carry sediment at a time, about 0.4 in flume runs | Egozi & Ashmore 2009; Ashmore 2022 | abstract; full sections |
| Shares of the flow | many braided rivers have one main channel that the others branch from, and its share stays about the same; no typical share. One case: 72 and 28 % | Ashmore 2022; Leopold & Wolman 1957, Green River | full sections; full text |
| Length along the river | from a confluence to the next split 4 to 5 widths of the channel between them; single lengths 0.3 to 3 times the mean | Hundey & Ashmore 2009; Ashmore 2022 | abstract; full sections |
| Depth | at a confluence 2 to 3 times the mean depth of the channels that meet, 5 at most; deep water takes 10 to 20 % of the wetted width | Ashmore 2022 | full sections |

Not obtained: a relation of the number of threads to stream power with its numbers (Robertson-Rintoul & Richards 1993; Bertoldi et al. 2009), the angles at which threads part, how much wider the bare gravel is than the water at mean or low flow, an index of the bed's relief, and the single-channel widths of Parker et al. 2007.

## What this supports

- Leopold & Wolman's line in SI is as the step's draft had it from memory, `S = 0.0125 Q^-0.44`, and it is for bankfull flow, about 4 times the mean.
- No line that was found lets the rivers of our plains braid: they have slopes of 0 to 0.001, and the lowest threshold at their flows is several times that.
- Our rivers are small for braiding. From 10 km² their bankfull flow, taken as 4 times the mean, has a median of 3.6 to 3.8 m³/s, and a quarter are above 10 m³/s. Measured on the two worlds of S47a's plan session, with bars up to S = 0.025: over Leopold & Wolman's line 38 to 41 % of those cells; over van den Berg's at D50 = 20 mm 0.8 to 1.2 %; at 40 mm 0.1 %; at 4 kW/m 0.1 to 0.2 %.
- When S47a starts: a thread may take the single channel's width law, as S47a's draft recommends, which Métivier et al. and Gaurav et al. support; a bed 2 to 3 times the single channel's width and a corridor of 3 bankfull widths are the only figures found for the bed's width and the room; 4 to 5 widths between a confluence and the next split is the only length scale. Each of these was read as an abstract or a quote and needs its source read first.
