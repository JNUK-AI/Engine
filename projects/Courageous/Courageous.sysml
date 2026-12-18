package CourageousDesign {
    doc /* Project allocation of EngineDesign::worldSystems (R11). */
    part def Walkthrough;
    part editor : Walkthrough;
    part player : Walkthrough;
    requirement <R01> sailorView {
        subject system : Walkthrough;
        doc /* Start each Play session in first person. Each Q press switches
               between eye level and following a sailor in 1939 Royal Navy
               uniform. Preserve heading, walking and deck interactions. */
    }
    assert satisfy sailorView by editor;
    assert satisfy sailorView by player;
    verification def DeckWalk {
        subject sut : Walkthrough;
        objective { verify sailorView; }
        doc /* Check held input, visible uniform, movement, return and restart. */
    }
}
