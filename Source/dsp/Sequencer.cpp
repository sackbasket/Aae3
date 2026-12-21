#include "Sequencer.h"

namespace engine
{
std::string SeqData::toString (const std::array<Step, numSteps>& s)
{
    std::string r;
    for (auto& st : s)
    {
        if (st.vel <= 0.0f) r += '.';
        else if (st.roll >= 2) r += (char) ('0' + st.roll);
        else if (st.vel < 0.45f) r += 'g';
        else if (st.vel < 0.68f) r += 'o';
        else if (st.vel < 0.9f) r += 'x';
        else r += 'X';
    }
    return r;
}

std::array<Step, numSteps> SeqData::fromString (const std::string& str)
{
    std::array<Step, numSteps> s {};
    for (int i = 0; i < numSteps && i < (int) str.size(); ++i)
    {
        const char c = str[(size_t) i];
        switch (c)
        {
            case 'g': s[(size_t) i].vel = 0.35f; break;
            case 'o': s[(size_t) i].vel = 0.55f; break;
            case 'x': s[(size_t) i].vel = 0.8f; break;
            case 'X': s[(size_t) i].vel = 1.0f; break;
            case '2': case '3': case '4': s[(size_t) i].vel = 0.8f; s[(size_t) i].roll = c - '0'; break;
            default: break;
        }
    }
    return s;
}

const std::vector<Groove>& grooves()
{
    // timing in steps at 100 % amount, velocity multipliers at 100 % amount
    static const std::vector<Groove> g = {
        { "Straight",  { 0 }, { 1,1,1,1, 1,1,1,1, 1,1,1,1, 1,1,1,1 } },
        { "Swing 8",   { 0,.333f,.667f,.333f, 0,.333f,.667f,.333f, 0,.333f,.667f,.333f, 0,.333f,.667f,.333f },
                       { 1,.85f,.9f,.85f, 1,.85f,.9f,.85f, 1,.85f,.9f,.85f, 1,.85f,.9f,.85f } },
        { "Swing 16",  { 0,.333f,0,.333f, 0,.333f,0,.333f, 0,.333f,0,.333f, 0,.333f,0,.333f },
                       { 1,.82f,1,.82f, 1,.82f,1,.82f, 1,.82f,1,.82f, 1,.82f,1,.82f } },
        { "Shuffle",   { 0,.5f,0,.5f, 0,.5f,0,.5f, 0,.5f,0,.5f, 0,.5f,0,.5f },
                       { 1,.75f,.95f,.75f, 1,.75f,.95f,.75f, 1,.75f,.95f,.75f, 1,.75f,.95f,.75f } },
        { "Lazy",      { 0,.25f,.1f,.25f, .12f,.25f,.1f,.25f, 0,.25f,.1f,.25f, .12f,.25f,.1f,.25f },
                       { 1,.72f,.9f,.72f, 1,.72f,.9f,.72f, 1,.72f,.9f,.72f, 1,.72f,.9f,.72f } },
        { "Rush",      { 0,-.15f,-.05f,-.15f, 0,-.15f,-.05f,-.15f, 0,-.15f,-.05f,-.15f, 0,-.15f,-.05f,-.15f },
                       { 1,.9f,.9f,.9f, 1,.9f,.9f,.9f, 1,.9f,.9f,.9f, 1,.9f,.9f,.9f } },
        { "Drag",      { 0,.12f,.12f,.12f, .2f,.12f,.12f,.12f, 0,.12f,.12f,.12f, .2f,.12f,.12f,.12f },
                       { 1,.9f,.95f,.9f, 1,.9f,.95f,.9f, 1,.9f,.95f,.9f, 1,.9f,.95f,.9f } },
        { "Stumble",   { 0,.1f,.35f,.05f, 0,.3f,.1f,.4f, 0,.05f,.4f,.15f, .1f,.35f,.05f,.25f },
                       { 1,.7f,.85f,.6f, .95f,.8f,.65f,.9f, 1,.6f,.85f,.75f, .95f,.7f,.8f,.65f } },
        { "Limp",      { 0,.5f,.3f,.6f, 0,.5f,.3f,.6f, 0,.5f,.3f,.6f, 0,.5f,.3f,.6f },
                       { 1,.7f,.85f,.7f, 1,.7f,.85f,.7f, 1,.7f,.85f,.7f, 1,.7f,.85f,.7f } },
        { "Bounce",    { 0,.167f,.333f,.167f, 0,.167f,.333f,.167f, 0,.167f,.333f,.167f, 0,.167f,.333f,.167f },
                       { 1,.6f,.85f,.6f, 1,.6f,.85f,.6f, 1,.6f,.85f,.6f, 1,.6f,.85f,.6f } },
        { "Wonky",     { 0,.28f,-.1f,.35f, .05f,.22f,.12f,.3f, -.05f,.32f,-.08f,.4f, .08f,.18f,.15f,.26f },
                       { 1,.8f,.9f,.7f, 1,.85f,.8f,.75f, 1,.8f,.9f,.7f, 1,.85f,.8f,.75f } },
        { "Human",     { 0,.06f,-.04f,.05f, .03f,-.05f,.04f,.07f, -.02f,.05f,.03f,-.04f, .04f,.06f,-.03f,.05f },
                       { 1,.9f,.95f,.88f, .97f,.92f,.96f,.9f, 1,.9f,.94f,.88f, .97f,.91f,.95f,.9f } },
        { "Gallop",    { 0,0,-.2f,-.1f, 0,0,-.2f,-.1f, 0,0,-.2f,-.1f, 0,0,-.2f,-.1f },
                       { 1,.7f,.9f,.8f, 1,.7f,.9f,.8f, 1,.7f,.9f,.8f, 1,.7f,.9f,.8f } },
        { "Half Swing",{ 0,.333f,.667f,1.0f, 1.333f,1.0f,.667f,.333f, 0,.333f,.667f,1.0f, 1.333f,1.0f,.667f,.333f },
                       { 1,.85f,.9f,.85f, .95f,.85f,.9f,.85f, 1,.85f,.9f,.85f, .95f,.85f,.9f,.85f } },
        { "Tilt",      { 0,.06f,.11f,.17f, .21f,.25f,.28f,.29f, .3f,.29f,.27f,.24f, .2f,.15f,.1f,.05f },
                       { 1,1,1,1, 1,1,1,1, 1,1,1,1, 1,1,1,1 } },
    };
    return g;
}
} // namespace engine
