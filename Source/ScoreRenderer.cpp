#include "ScoreRenderer.h"

#include <algorithm>
#include <cmath>

#include <toolkit.h>

namespace
{
    juce::File resourceDirectory()
    {
        const auto bundled = juce::File::getSpecialLocation (juce::File::currentApplicationFile)
                                 .getChildFile ("Contents/Resources/verovio");

        if (bundled.isDirectory())
            return bundled;

        const auto executableBundle = juce::File::getSpecialLocation (juce::File::currentExecutableFile)
                                          .getParentDirectory().getParentDirectory()
                                          .getChildFile ("Resources/verovio");

        if (executableBundle.isDirectory())
            return executableBundle;

        return juce::File (__FILE__).getParentDirectory().getParentDirectory()
                   .getChildFile ("external/verovio/data");
    }

    bool classContains (const juce::XmlElement& element, const juce::String& name)
    {
        const auto classes = " " + element.getStringAttribute ("class") + " ";
        return classes.contains (" " + name + " ");
    }

    const juce::XmlElement* findByClass (const juce::XmlElement& element, const juce::String& name)
    {
        if (classContains (element, name))
            return &element;

        for (auto* child : element.getChildIterator())
            if (auto* found = findByClass (*child, name))
                return found;

        return nullptr;
    }

    void collectByClass (const juce::XmlElement& element, const juce::String& name,
                         std::vector<const juce::XmlElement*>& found)
    {
        if (classContains (element, name) && ! classContains (element, "bounding-box"))
            found.push_back (&element);

        for (auto* child : element.getChildIterator())
            collectByClass (*child, name, found);
    }

    /** Gives every measure on one line of music the same top and bottom. */
    void alignLine (std::vector<ScorePage::MeasureBox>& measures, size_t first)
    {
        juce::Rectangle<float> line;

        for (auto i = first; i < measures.size(); ++i)
            if (! measures[i].bounds.isEmpty())
                line = line.isEmpty() ? measures[i].bounds : line.getUnion (measures[i].bounds);

        for (auto i = first; i < measures.size(); ++i)
        {
            auto& bounds = measures[i].bounds;

            if (! bounds.isEmpty())
                bounds = bounds.withY (line.getY()).withHeight (line.getHeight());
        }
    }

    void unionBoundingRects (const juce::XmlElement& element, juce::Rectangle<float>& box)
    {
        if (classContains (element, "bounding-box"))
        {
            if (auto* rect = element.getChildByName ("rect"))
            {
                const juce::Rectangle<float> next { (float) rect->getDoubleAttribute ("x"),
                                                    (float) rect->getDoubleAttribute ("y"),
                                                    (float) rect->getDoubleAttribute ("width"),
                                                    (float) rect->getDoubleAttribute ("height") };

                if (! next.isEmpty())
                    box = box.isEmpty() ? next : box.getUnion (next);
            }
        }

        for (auto* child : element.getChildIterator())
            unionBoundingRects (*child, box);
    }

    /** Ties and slurs can reach into later measures, so the box follows the staves. */
    juce::Rectangle<float> measureBox (const juce::XmlElement& measure)
    {
        juce::Rectangle<float> box;

        for (auto* child : measure.getChildIterator())
        {
            if (classContains (*child, "bounding-box"))
                continue;

            if (classContains (*child, "staff") || classContains (*child, "barLine"))
                unionBoundingRects (*child, box);
        }

        if (box.isEmpty())
            unionBoundingRects (measure, box);

        return box;
    }

    int measureIndexFromId (const juce::XmlElement& measure, int fallback)
    {
        const auto id = measure.getStringAttribute ("id");

        if (id.startsWith ("am-measure-"))
            return id.fromFirstOccurrenceOf ("am-measure-", false, false).getIntValue();

        return fallback;
    }

    struct SvgMap
    {
        float marginX = 0.0f;
        float marginY = 0.0f;
        float scaleX = 1.0f;
        float scaleY = 1.0f;
    };

    float svgLength (const juce::String& text)
    {
        return text.retainCharacters ("0123456789.-").getFloatValue();
    }

    SvgMap mapFromSvg (const juce::XmlElement& svg)
    {
        SvgMap map;
        const auto width = svgLength (svg.getStringAttribute ("width"));
        const auto height = svgLength (svg.getStringAttribute ("height"));

        if (auto* scaled = findByClass (svg, "definition-scale"))
        {
            const auto parts = juce::StringArray::fromTokens (scaled->getStringAttribute ("viewBox"), " ,", {});

            if (parts.size() >= 4)
            {
                const auto viewWidth = parts[2].getFloatValue();
                const auto viewHeight = parts[3].getFloatValue();

                if (viewWidth > 0.0f && width > 0.0f)
                    map.scaleX = width / viewWidth;

                if (viewHeight > 0.0f && height > 0.0f)
                    map.scaleY = height / viewHeight;
            }
        }

        if (auto* margin = findByClass (svg, "page-margin"))
        {
            const auto transform = margin->getStringAttribute ("transform");
            const auto open = transform.indexOfChar ('(');
            const auto close = transform.indexOfChar (')');

            if (open >= 0 && close > open)
            {
                const auto values = juce::StringArray::fromTokens (transform.substring (open + 1, close), ",", {});

                if (values.size() >= 1)
                    map.marginX = values[0].getFloatValue();

                if (values.size() >= 2)
                    map.marginY = values[1].getFloatValue();
                else if (values.size() == 1)
                {
                    const auto spaced = juce::StringArray::fromTokens (values[0], " ", {});

                    if (spaced.size() >= 2)
                    {
                        map.marginX = spaced[0].getFloatValue();
                        map.marginY = spaced[1].getFloatValue();
                    }
                }
            }
        }

        return map;
    }

    juce::Rectangle<float> toImageSpace (juce::Rectangle<float> box, const SvgMap& map, juce::Point<float> origin)
    {
        if (box.isEmpty())
            return {};

        return { (box.getX() + map.marginX) * map.scaleX - origin.x,
                 (box.getY() + map.marginY) * map.scaleY - origin.y,
                 box.getWidth() * map.scaleX,
                 box.getHeight() * map.scaleY };
    }

    struct Raster
    {
        juce::Image image;
        juce::Point<float> origin;
    };

    Raster imageFromSvg (const juce::String& svg)
    {
        auto drawable = juce::Drawable::createFromSVGString (svg);

        if (drawable == nullptr)
            return {};

        const auto bounds = drawable->getDrawableBounds();

        if (bounds.isEmpty())
            return {};

        Raster raster;
        raster.origin = bounds.getPosition();
        const auto width = juce::jmax (1, (int) std::ceil (bounds.getWidth()));
        const auto height = juce::jmax (1, (int) std::ceil (bounds.getHeight()));
        raster.image = juce::Image (juce::Image::ARGB, width, height, true);
        juce::Graphics g (raster.image);
        g.fillAll (juce::Colours::white);
        drawable->draw (g, 1.0f, juce::AffineTransform::translation (-bounds.getX(), -bounds.getY()));
        return raster;
    }
}

struct ScoreRenderer::Impl
{
    vrv::Toolkit toolkit { false };
};

ScoreRenderer::ScoreRenderer()
    : impl (std::make_unique<Impl>())
{
    ready = impl->toolkit.SetResourcePath (resourceDirectory().getFullPathName().toStdString());
}

ScoreRenderer::~ScoreRenderer() = default;

std::vector<ScorePage> ScoreRenderer::render (const juce::String& musicXml, int pageWidth)
{
    std::vector<ScorePage> pages;

    if (! ready || musicXml.isEmpty())
        return pages;

    const auto width = juce::jlimit (100, 100000, pageWidth);
    const auto options = juce::String ("{\"pageWidth\": ") + juce::String (width)
                       + ", \"scale\": " + juce::String (notationScale)
                       + ", \"adjustPageHeight\": true, \"breaks\": \"auto\""
                         ", \"header\": \"none\", \"footer\": \"none\", \"svgBoundingBoxes\": true}";

    if (! impl->toolkit.SetOptions (options.toStdString()))
        return pages;

    if (! impl->toolkit.LoadData (musicXml.toStdString()))
        return pages;

    const auto pageCount = impl->toolkit.GetPageCount();
    auto measureIndex = 0;

    for (int pageNo = 1; pageNo <= pageCount; ++pageNo)
    {
        const auto svg = juce::String (impl->toolkit.RenderToSVG (pageNo, false));
        auto xml = juce::parseXML (svg);
        const auto raster = imageFromSvg (svg);

        ScorePage page;
        page.image = raster.image;

        if (xml != nullptr && page.image.isValid())
        {
            const auto map = mapFromSvg (*xml);
            std::vector<const juce::XmlElement*> systems;
            collectByClass (*xml, "system", systems);

            if (systems.empty())
                systems.push_back (xml.get());

            for (auto* system : systems)
            {
                std::vector<const juce::XmlElement*> measures;
                collectByClass (*system, "measure", measures);
                const auto first = page.measures.size();

                for (auto* measure : measures)
                {
                    ScorePage::MeasureBox box;
                    box.index = measureIndexFromId (*measure, measureIndex);
                    measureIndex = box.index + 1;
                    box.bounds = toImageSpace (measureBox (*measure), map, raster.origin);
                    page.measures.push_back (box);
                }

                alignLine (page.measures, first);
            }
        }

        if (page.image.isValid())
            pages.push_back (std::move (page));
    }

    return pages;
}
