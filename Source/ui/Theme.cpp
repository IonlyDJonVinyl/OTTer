#include "Theme.h"

using namespace juce;

namespace otter::theme
{
static const String& uiFamily()
{
    static const String family = []
    {
        const auto names = Font::findAllTypefaceNames();
        return names.contains ("Bahnschrift") ? String ("Bahnschrift") : Font::getDefaultSansSerifFontName();
    }();
    return family;
}

static String styleFor (const String& family, Weight w)
{
    static const StringArray styles = Font::findAllTypefaceStyles (uiFamily());
    const char* wanted = w == Weight::light ? "Light"
                       : w == Weight::regular ? "Regular"
                       : w == Weight::semibold ? "SemiBold" : "Bold";
    if (styles.contains (wanted)) return wanted;
    ignoreUnused (family);
    return (w == Weight::semibold || w == Weight::bold) ? "Bold" : "Regular";
}

Font font (float height, Weight weight, float tracking)
{
    const auto& family = uiFamily();
    Font f (FontOptions (family, styleFor (family, weight), height));
    if (tracking != 0.0f)
        f.setExtraKerningFactor (tracking);
    return f;
}

Font wordmark (float height)
{
    static const bool hasBlack = Font::findAllTypefaceNames().contains ("Segoe UI Black");
    if (hasBlack)
        return Font (FontOptions ("Segoe UI Black", "Italic", height));
    return Font (FontOptions (height).withStyle ("Bold Italic"));
}

void drawPaw (Graphics& g, Rectangle<float> a, Colour c)
{
    const float s = jmin (a.getWidth(), a.getHeight());
    const auto o = a.getCentre();
    Path p;
    // main pad: soft rounded triangle
    p.startNewSubPath (o.x, o.y - s * 0.02f);
    p.cubicTo (o.x + s * 0.30f, o.y - s * 0.02f, o.x + s * 0.36f, o.y + s * 0.34f, o.x + s * 0.16f, o.y + s * 0.38f);
    p.cubicTo (o.x + s * 0.06f, o.y + s * 0.40f, o.x - s * 0.06f, o.y + s * 0.40f, o.x - s * 0.16f, o.y + s * 0.38f);
    p.cubicTo (o.x - s * 0.36f, o.y + s * 0.34f, o.x - s * 0.30f, o.y - s * 0.02f, o.x, o.y - s * 0.02f);
    p.closeSubPath();
    const float toes[4][3] = { { -0.36f, -0.14f, -0.35f }, { -0.13f, -0.36f, -0.12f },
                               { 0.13f, -0.36f, 0.12f }, { 0.36f, -0.14f, 0.35f } };
    for (auto& t : toes)
    {
        Path toe;
        toe.addEllipse (-s * 0.10f, -s * 0.13f, s * 0.20f, s * 0.26f);
        p.addPath (toe, AffineTransform::rotation (t[2]).translated (o.x + t[0] * s, o.y + t[1] * s));
    }
    g.setColour (c);
    g.fillPath (p);
}

Path chevronDown (Rectangle<float> a)
{
    Path p;
    p.startNewSubPath (a.getX(), a.getY());
    p.lineTo (a.getCentreX(), a.getBottom());
    p.lineTo (a.getRight(), a.getY());
    return p;
}
} // namespace otter::theme
