package CourageousDesign {
    doc /* Project allocation of EngineDesign::worldSystems (R11). */
    part def Walkthrough;
    part editor : Walkthrough;
    part player : Walkthrough;
    requirement <R01> sailorView {
        subject system : Walkthrough;
        doc /* Start each Play session in first person. Each Q press switches
               between eye level and following a sailor in 1939 Royal Navy
               uniform with adult proportions, a white cap, a striped blue collar
               and flared trousers. Bend knees and elbows while walking, plant
               shoes on the deck and step sideways when strafing. Match planted
               soles to individual companionway treads in both directions. Maintain
               user-controlled follow pitch and continuous camera travel
               across stair landings. Keep the camera above the treads on descent. Limit third-person
               yaw to 180 degrees per second with a rapidly decaying release
               of less than 1.5 degrees over at most 100 ms. Keep the sailor
               balanced when alternating diagonal and straight travel. Step
               in place when rotating without walking. Preserve direct first-person look,
               walking and deck interactions. */
    }
    assert satisfy sailorView by editor;
    assert satisfy sailorView by player;
    verification def DeckWalk {
        subject sut : Walkthrough;
        objective { verify sailorView; }
        doc /* Check alternating steps on the spot, rapid turning and decay while walking, diagonal transitions, perspective changes, held input, figure dimensions, cap and collar, shoe contact on deck and on ascending and descending stairs, camera clearance on descent and continuity at both landings, sidesteps, return and restart. */
    }
}
