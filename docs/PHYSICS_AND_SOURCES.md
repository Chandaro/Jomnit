# Is the simulated world real physics?

Back to the [main README](../README.md).

Jomnit learned from simulated crashes, so it matters that the simulator isn't just a made-up world. This page shows what we
**checked** against known formulas, where the rest **comes from**, and what we **estimated**.

> It is realistic, not identical to real life. No real crash has been tested yet.

## 1. Checked against known physics

`tools\physics_check.cmd` builds the simulator and compares it with textbook formulas (Windows, Visual Studio C++).
Each "theory" value comes from a formula, not from the simulator's own result.

| What | Simulator | Theory | Difference |
|---|---:|---:|---:|
| Standing still: the sensor reads gravity | 1.000 g | 1.000 g | 0.0% |
| Standing still: share of the weight on the front wheel | 0.447 | 0.449 | −0.4% |
| Free fall: drop in 0.5 s (g·t²/2) | 1.228 m | 1.226 m | +0.2% |
| Turning at 29 km/h, leaning 35°: side force | 0.593 g | 0.585 g | +1.4% |
| Turning at 54 km/h, leaning 35°: side force | 0.586 g | 0.584 g | +0.3% |
| Turning at 90 km/h, leaning 35°: side force | 0.584 g | 0.582 g | +0.3% |
| Coasting at 90 km/h: slowed by air and tyres | 0.780 m/s² | 0.787 m/s² | −0.9% |
| Tipping over at a stop: time from 3° to 9° | 0.345 s | 0.347 s | −0.5% |
| Sliding on its side from 42 km/h (v²/2μg, μ = 0.45) | 16.7 m | 15.4 m | +8.6% |
| Road roughness, class B (ISO 8608: 32 to 128) | 64 | 64 | in the class |
| Road roughness, class C (128 to 512) | 249 | 256 | in the class |
| Road roughness, class D (512 to 2,048) | 1,020 | 1,024 | in the class |
| Road roughness, class E (2,048 to 8,192) | 4,899 | 4,096 | in the class |
| How roughness falls with wavelength (ISO 8608: −2) | −2.01 | −2.00 | +0.4% |

Roughness is in 10⁻⁶ m³. The turning formula includes the width of the tyres and the gyroscopic effect of the wheels.
Also checked: turning the bars left makes the bike lean right (countersteering), a locked wheel keeps 80–100% of its grip,
and the hardest stop (0.89 g) stays under the physical limit (1.05 g).

These checks show that the simulator follows the formulas. They don't show that every number we put into it matches a real
Cambodian road or bike: see [what we estimated](#4-what-we-estimated).

## 2. What the check found

The first run found three mistakes, all in how the wheels pass forces to the bike:

1. The front wheel carried 41% of the weight instead of 45%.
2. Tyre width was mostly ignored in turns, so the side force at a given lean was 13–17% too high.
3. Rolling resistance had no effect while coasting (about 0.14 m/s² missing).

They are corrected in `Source/MotoFallSim/Core/Moto.cpp`. **The model in the app was trained before the correction**, so we
tested it on 5,000 new rides made with the corrected physics (4,983 usable):

| Same app model | Crashes handled correctly | False alarms |
|---|---:|---:|
| Rides with the old physics | 1,392 / 1,394 | 0 / 3,578 |
| Rides with the **corrected physics** | **1,369 / 1,371** | **0 / 3,612** |

The two wrong ones on the corrected rides were alarms that came before the crash, not missed crashes. All these rides are on
road networks the model never saw. It still works on physics it wasn't trained on, which is a good sign but not proof
for real crashes.

## 3. Where it comes from

| Part | What we used | Source |
|---|---|---|
| Motorcycle | Wheelbase, steering angle, trail, gyroscopic effect of the wheels | [1], with our own settings for five bike types |
| Tyres | Slip and lean forces, grip that drops after its peak (simplified, not the full Magic Formula) | [2] [3] |
| Road bumps | ISO 8608 roughness classes A to E | [4] [5] |
| Flooded roads | Full hydroplaning near 9·√(tyre pressure in psi) knots, about 100 km/h | [6] |
| Sliding on its side | Friction of about 0.45 on dry asphalt | [7] [8] |
| Cambodian roads | 82% of rural roads are unpaved | [9] [10] |
| Cambodian crashes | Most of the dead are motorcycle riders. Speeding, not giving way, wrong side of the road | [11] [12] [13] |
| MPU6050 sensor | Range, scale, noise, filter | [14] |
| Different bike, load, rider, weather every ride | Domain randomization | [15] |
| AI model | Random forest (scikit-learn) | [16] [17] |
| 3D view | Unreal Engine 5.7 shows the rides; our own C++ code makes them, 1,000 steps a second | [18] |
| Textures, sky, models | Scanned materials, CC0 | [19] |
| Hospitals in the app | Positions and phone numbers | [HOSPITALS.md](HOSPITALS.md#sources) |

## 4. What we estimated

Reasonable values chosen by us, not measured in Cambodia:

- grip of laterite, mud, wet paint, steel rails and wooden bridges
- size and number of potholes, ruts, washboard ripples and floods
- the mix of vehicles, passengers and cargo, and how many ride the wrong way
- rain on 40% of rides
- riding style and reaction time (0.7–1.4 s in normal riding)
- engine vibration: synthetic, no recording from a real motorbike

Every ride gets different random values, so the model can't depend on one exact guess.

**Next step:** record real rides, and compare with a public set of staged motorcycle falls:
A. Boubezoul et al., *Dataset on powered two wheelers fall and critical events detection*, Data in Brief, 2019,
[doi:10.1016/j.dib.2019.103828](https://doi.org/10.1016/j.dib.2019.103828) (not used so far).

## 5. References

1. V. Cossalter, *Motorcycle Dynamics*, 2nd ed., Lulu, 2006. ISBN 978-1-4303-0861-4
2. H. B. Pacejka, *Tire and Vehicle Dynamics*, 3rd ed., Butterworth-Heinemann, 2012. ISBN 978-0-08-097016-5
3. R. S. Sharp, S. Evangelou, D. J. N. Limebeer, "Advances in the Modelling of Motorcycle Dynamics", *Multibody System Dynamics* 12, 251–283, 2004. [doi](https://doi.org/10.1023/B:MUBO.0000049195.60868.A2)
4. ISO 8608:2016, *Mechanical vibration — Road surface profiles — Reporting of measured data*. [iso.org](https://www.iso.org/standard/71202.html)
5. ISO 8608 class values as reprinted in "Road Roughness Recognition", *Machines* 13(5), 391, 2025. [mdpi.com](https://www.mdpi.com/2075-1702/13/5/391)
6. W. B. Horne, R. C. Dreher, *Phenomena of Pneumatic Tire Hydroplaning*, NASA TN D-2056, 1963, equation 4. [ntrs.nasa.gov](https://ntrs.nasa.gov/citations/19640000612)
7. T. Carter et al., "Measurement of Motorcycle Slide Coefficients", SAE 961017, 1996. [doi](https://doi.org/10.4271/961017)
8. Medwell et al., "Motorcycle Slide to Stop Tests", SAE 970963, 1997. [saemobilus.sae.org](https://saemobilus.sae.org/papers/motorcycle-slide-stop-tests-970963)
9. UNDP Cambodia, "De-risking Rural Roads from Changing Climate", 2026. [undp.org](https://www.undp.org/cambodia/blog/de-risking-rural-roads-changing-climate)
10. World Bank, "Connecting Communities and Boosting Opportunity", 2026. [worldbank.org](https://www.worldbank.org/en/news/feature/2026/02/09/connecting-communities-and-boosting-opportunity-resilient-roads-transform-rural-cambodia)
11. UNDP and National Road Safety Committee, *Road Traffic Accidents in Cambodia*, 2021 (about three quarters of those killed were motorbike users). [undp.org](https://www.undp.org/cambodia/publications/road-traffic-accidents-cambodia)
12. Cambodianess, "Over 1,400 Killed in Cambodia Traffic Accidents Despite Sharp Decline in Crashes" (2025, ministry figures). [cambodianess.com](https://cambodianess.com/article/over-1400-killed-in-cambodia-traffic-accidents-despite-sharp-decline-in-crashes)
13. Viet Nam News / Phnom Penh Post, "Traffic fatalities in Cambodia fall five per cent in 2024" (motorcyclists 70–80% of deaths). [vietnamnews.vn](https://vietnamnews.vn/world/1690647/traffic-fatalities-in-cambodia-fall-five-per-cent-in-2024.html)
14. InvenSense, *MPU-6000 and MPU-6050 Product Specification*, PS-MPU-6000A-00, rev. 3.4. [PDF](https://www.mikrocontroller.net/attachment/236856/MPU-6050.pdf)
15. J. Tobin et al., "Domain Randomization for Transferring Deep Neural Networks from Simulation to the Real World", IROS 2017. [arXiv](https://arxiv.org/abs/1703.06907)
16. L. Breiman, "Random Forests", *Machine Learning* 45, 5–32, 2001. [doi](https://doi.org/10.1023/A:1010933404324)
17. [scikit-learn](https://scikit-learn.org)
18. Epic Games, [Unreal Engine](https://www.unrealengine.com) 5.7
19. [Poly Haven](https://polyhaven.com) (CC0). The list of assets is in [SIMULATOR.md](SIMULATOR.md#graphics-assets)
