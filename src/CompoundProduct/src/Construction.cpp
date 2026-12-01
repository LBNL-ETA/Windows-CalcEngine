#include <algorithm>
#include <cmath>
#include <iterator>
#include <numeric>
#include <ranges>
#include <stdexcept>

#include "Construction.hpp"
#include "SeriesUtilities.hpp"

using FenestrationCommon::CSeries;
using FenestrationCommon::Side;

namespace CompoundProduct
{
    namespace
    {
        //! External properties of the part of the assembly that has been processed so far.
        struct PointProperties
        {
            double Tf{0};
            double Tb{0};
            double Rf{0};
            double Rb{0};
        };

        [[nodiscard]] PointProperties interfaceAt(const Interface & layerInterface,
                                                  const size_t index)
        {
            return {.Tf = layerInterface.front.t[index].value(),
                    .Tb = layerInterface.back.t[index].value(),
                    .Rf = layerInterface.front.r[index].value(),
                    .Rb = layerInterface.back.r[index].value()};
        }

        //! Adds one bulk layer and the part "back" behind it to the part "front". The result is
        //! one part.
        [[nodiscard]] PointProperties append(const PointProperties & front,
                                             const double internalTransmittance,
                                             const PointProperties & back)
        {
            const auto tauSquared{internalTransmittance * internalTransmittance};
            const auto denominator{
              Helper::nonZero(1.0 - front.Rb * back.Rf * tauSquared)};
            const auto frontRoundTrip{front.Tf * front.Tb};
            const auto backRoundTrip{back.Tf * back.Tb};
            return {.Tf = front.Tf * back.Tf
                                          * internalTransmittance / denominator,
                    .Tb = front.Tb * back.Tb
                                         * internalTransmittance / denominator,
                    .Rf = front.Rf
                                        + frontRoundTrip * back.Rf * tauSquared
                                            / denominator,
                    .Rb = back.Rb
                                       + backRoundTrip * front.Rb * tauSquared
                                           / denominator};
        }

        using Segments = std::vector<Assembly::Segment>;

        [[nodiscard]] PointProperties
          constructAt(const Interface & front, const Segments & segments, const size_t index)
        {
            return std::accumulate(
              segments.begin(),
              segments.end(),
              interfaceAt(front, index),
              [&](const PointProperties & soFar, const Assembly::Segment & segment) {
                  return append(soFar,
                                segment.bulk.tau[index].value(),
                                interfaceAt(segment.backInterface, index));
              });
        }

        [[nodiscard]] std::vector<const CSeries *> seriesOf(const Interface & layerInterface)
        {
            return {&layerInterface.front.t,
                    &layerInterface.back.t,
                    &layerInterface.front.r,
                    &layerInterface.back.r};
        }

        [[nodiscard]] std::vector<const CSeries *> allSeries(const Interface & front,
                                                             const Segments & segments)
        {
            auto result{seriesOf(front)};
            for(const auto & segment : segments)
            {
                result.push_back(&segment.bulk.tau);
                std::ranges::copy(seriesOf(segment.backInterface), std::back_inserter(result));
            }
            return result;
        }

        [[nodiscard]] ExternalProperties construct(const Interface & front,
                                                   const Segments & segments)
        {
            Helper::requireSameWavelengths(allSeries(front, segments));
            const auto wavelengths{front.front.t.getXArray()};
            std::vector<PointProperties> points(wavelengths.size());
            std::ranges::transform(std::views::iota(size_t{0}, wavelengths.size()),
                                   points.begin(),
                                   [&](const size_t index) {
                                       return constructAt(front, segments, index);
                                   });
            const auto series{[&](double PointProperties::* member) {
                return Helper::makeSeries(
                  wavelengths, [&](const size_t index) { return points[index].*member; });
            }};
            return {.Tf = series(&PointProperties::Tf),
                    .Tb = series(&PointProperties::Tb),
                    .Rf = series(&PointProperties::Rf),
                    .Rb = series(&PointProperties::Rb)};
        }

        //! A part that is known only as a whole acts in an assembly as one interface with the
        //! external properties of the part.
        [[nodiscard]] Interface asInterface(const ExternalProperties & part)
        {
            return {.front = {.t = part.Tf, .r = part.Rf}, .back = {.t = part.Tb, .r = part.Rb}};
        }

        //! The interface with the given side towards the given medium. An interface that may be
        //! turned is flipped if its other side has that medium. A medium that is not stated is
        //! not checked.
        [[nodiscard]] Interface towards(const Interface & layerInterface,
                                        const Side side,
                                        const std::optional<Medium> & medium,
                                        const bool mayBeTurned)
        {
            const auto & near{side == Side::Front ? layerInterface.front : layerInterface.back};
            const auto & far{side == Side::Front ? layerInterface.back : layerInterface.front};
            if(!near.medium.has_value() || !medium.has_value() || near.medium == medium)
            {
                return layerInterface;
            }
            if(mayBeTurned && far.medium == medium)
            {
                return layerInterface.flipped();
            }
            throw std::runtime_error("Compound product: the medium of an interface does not match "
                                     "the medium of the bulk layer next to it.");
        }

        //! Wavelengths at which a layer absorbs strongly without being opaque. The internal
        //! transmittance at a smaller thickness is not reliable there (Optics 5.1). A layer
        //! with the internal transmittance zero is opaque and is not reported here.
        [[nodiscard]] std::vector<Diagnostic>
          thicknessReductionDiagnostics(const CSeries & tau,
                                        const double thicknessRatio,
                                        const Tolerances & tolerances)
        {
            std::vector<Diagnostic> result;
            if(thicknessRatio >= 1.0)
            {
                return result;
            }
            for(const auto & point : tau)
            {
                if(point.value() > 0.0 && point.value() < tolerances.sensitivityThreshold)
                {
                    result.push_back({.wavelength = point.x(),
                                      .warning = Warning::InsensitiveThicknessReduction});
                }
            }
            return result;
        }

        //! The interface in front of the bulk layer of the segment with the given index.
        [[nodiscard]] const Interface &
          interfaceInFrontOf(const Interface & front, const Segments & segments, const size_t index)
        {
            return index == 0 ? front : segments[index - 1].backInterface;
        }
    }   // namespace

    Assembly::Assembly(const Interface & frontPart) : m_Front{frontPart}
    {}

    Assembly::Assembly(const ExternalProperties & frontPart) : m_Front{asInterface(frontPart)}
    {}

    Assembly Assembly::append(const Bulk & bulk, const Interface & part) const
    {
        return append(bulk, Assembly{part});
    }

    Assembly Assembly::append(const Bulk & bulk, const ExternalProperties & part) const
    {
        return append(bulk, Assembly{part});
    }

    Assembly Assembly::append(const Bulk & bulk, const Assembly & part) const
    {
        auto result{withBackTowards(bulk.medium)};
        const auto backPart{part.withFrontTowards(bulk.medium)};
        result.m_Segments.push_back({.bulk = bulk, .backInterface = backPart.m_Front});
        std::ranges::copy(backPart.m_Segments, std::back_inserter(result.m_Segments));
        return result;
    }

    Assembly Assembly::append(const Bulk & bulk) const
    {
        return append(bulk, nonReflectingInterface(bulk.tau.getXArray(), bulk.medium));
    }

    Assembly Assembly::withFrontTowards(const std::optional<Medium> & medium) const
    {
        auto result{*this};
        result.m_Front = towards(m_Front, Side::Front, medium, m_Segments.empty());
        return result;
    }

    Assembly Assembly::withBackTowards(const std::optional<Medium> & medium) const
    {
        auto result{*this};
        if(m_Segments.empty())
        {
            result.m_Front = towards(m_Front, Side::Back, medium, true);
            return result;
        }
        auto & last{result.m_Segments.back().backInterface};
        last = towards(last, Side::Back, medium, false);
        return result;
    }

    //! The last interface becomes the first one. Every bulk layer is then followed by the
    //! interface that was in front of it.
    Assembly Assembly::flipped() const
    {
        auto result{*this};
        result.m_Front =
          m_Segments.empty() ? m_Front.flipped() : m_Segments.back().backInterface.flipped();
        result.m_Segments.clear();
        for(const auto index : std::views::iota(size_t{0}, m_Segments.size()) | std::views::reverse)
        {
            result.m_Segments.push_back(
              {.bulk = m_Segments[index].bulk,
               .backInterface = interfaceInFrontOf(m_Front, m_Segments, index).flipped()});
        }
        return result;
    }

    const Interface & Assembly::front() const
    {
        return m_Front;
    }

    const std::vector<Assembly::Segment> & Assembly::segments() const
    {
        return m_Segments;
    }

    ExternalProperties Assembly::externalProperties() const
    {
        return construct(m_Front, m_Segments);
    }

    Interface nonReflectingInterface(const std::vector<double> & wavelengths,
                                     const std::optional<Medium> & frontMedium,
                                     const std::optional<Medium> & backMedium)
    {
        const auto constant{[&](const double value) {
            return Helper::makeSeries(wavelengths, [=](const size_t) { return value; });
        }};
        return {.front = {.t = constant(1.0), .r = constant(0.0), .medium = frontMedium},
                .back = {.t = constant(1.0), .r = constant(0.0), .medium = backMedium}};
    }

    Interface Interface::flipped() const
    {
        return {.front = back, .back = front};
    }

    ExternalProperties ExternalProperties::flipped() const
    {
        return {.Tf = Tb, .Tb = Tf, .Rf = Rb, .Rb = Rf};
    }

    WithDiagnostics<Bulk> Bulk::atThickness(const double newThickness,
                                            const Tolerances & tolerances) const
    {
        if(thickness <= 0.0 || newThickness < 0.0)
        {
            throw std::runtime_error("Compound product: thickness must be positive.");
        }
        const auto exponent{newThickness / thickness};
        const Bulk changed{.tau = Helper::makeSeries(tau.getXArray(),
                                                     [&](const size_t index) {
                                                         return std::pow(
                                                           std::max(tau[index].value(), 0.0),
                                                           exponent);
                                                     }),
                           .thickness = newThickness,
                           .medium = medium};
        return {.value = changed,
                .diagnostics = thicknessReductionDiagnostics(tau, exponent, tolerances)};
    }

    std::vector<double> commonWavelengths(const std::vector<ExternalProperties> & products)
    {
        std::vector<double> result;
        for(const auto & product : products)
        {
            std::ranges::copy(product.Tf.getXArray(),
                              std::back_inserter(result));
        }
        std::ranges::sort(result);
        const auto duplicates{
          std::ranges::unique(result, [](const double left, const double right) {
              return std::abs(left - right) < Helper::WavelengthTolerance;
          })};
        result.erase(duplicates.begin(), duplicates.end());
        return result;
    }
}   // namespace CompoundProduct
