# HMS Courageous · September 1939

Walk a Royal Navy aircraft carrier from the bridge to the boiler rooms. Ride the lifts through two hangars or follow a Fairey Swordfish on a practice flight over the Atlantic.

![HMS Courageous underway, seen from above the starboard quarter](images/courageous.jpg)

## Quick start

Install [Engine’s build dependencies](../../README.md#dependencies). From the repository root, build the player with the ship extension and open the walkthrough.

```sh
cmake --preset courageous
cmake --build --preset courageous --target player
./build/courageous/player projects/Courageous/Courageous.world
```

You start on the flight deck facing the bow. Press **Shift+4** to watch the flight, or walk forward to inspect the aircraft.

| Swordfish Mk I on the flight deck | Pilot, observer and rear gunner |
|---|---|
| ![Swordfish with wings spread and a practice torpedo under the fuselage](images/swordfish.jpg) | ![Looking down into the three open cockpits](images/cockpits.jpg) |

## Practice flight

| Takeoff over the bow | Practice torpedo drop |
|---|---|
| ![Swordfish lifting clear of the flight deck](images/takeoff.jpg) | ![Red-nosed practice torpedo falling from the Swordfish towards the sea](images/torpedo.jpg) |

The camera follows a 102-second circuit through takeoff, release, landing and rearming. Walking resumes automatically.

If **Shift+4** does nothing, raise both lifts and let all deck machinery stop. Keep only the original Swordfish on deck, at its starting position with wings spread. Reopen the world to reset.

## Controls

Use the top-row number keys. Pause to release the mouse.

| Key | Action |
|---|---|
| WASD · Mouse or arrows | Walk · Look around |
| Shift · Q | Run · Switch between first person and following a sailor |
| 1 | Open or close the bow doors |
| 2 / 3 | Operate the forward / aft lift one deck at a time |
| Shift+2 / Shift+3 | Descend from the upper to the lower hangar |
| 4 | Fold or spread the nearest aircraft’s wings |
| 5 / 6 | Load or unload the forward / aft lift |
| Space · Esc | Pause or resume · Exit the player |

## Transfer a Swordfish

| Forward lift at the upper hangar | Forward lift at the lower hangar |
|---|---|
| ![Looking down from the flight deck at a folded Swordfish one deck below](images/lift-upper.jpg) | ![The same aircraft two decks down, with the upper hangar visible above it](images/lift-lower.jpg) |

To reach the lower hangar, press **4 → 5 → 2 → Shift+2 → 5 → 4**. Wait for each movement to finish. Walk beside the aircraft as it travels forward and board the lift next to it. Keep clear of the wings and tow path.

Skip **Shift+2** for the upper hangar. Press **2** once per deck to ride back up.

## Explore the ship

| Bridge | Upper hangar |
|---|---|
| ![Helm and engine order telegraphs on the bridge](images/helm.jpg) | ![A parked Swordfish beneath the hangar girders](images/hangar.jpg) |

Enter the island through the door below the bridge windows. Follow **BRIDGE** to the helm or **HANGARS** down to the galleries. From the aft **MESS** stairs, follow **MAIN**, **DYNAMOS** and **PLANT** to the machinery floor.

The layout interprets period drawings and photographs. No complete 1939 interior plan was available.

[Editor](Reference.md#open-in-the-editor) · [Walking routes](Reference.md#find-your-way) · [Historical sources and limits](Reference.md#dimensions-and-historical-limits) · [Development](Reference.md#development) · [Tests](Reference.md#demonstration-checks)
