#include <cmath>
#include <stdexcept>

#include <gtest/gtest.h>

#include "CompoundProductTestHelper.hpp"

using namespace CompoundProduct;
using namespace CompoundProductTest;
using FenestrationCommon::Side;

namespace
{
    const std::vector<double> wavelengths{0.4, 0.6};

    // Thicknesses of the layers of the tests. The unit is free.
    constexpr double GlassThickness{6.0};
    constexpr double InterlayerThickness{0.76};

    Monolithic glass()
    {
        return {.surfaceReflectance = series(wavelengths, {0.04, 0.05}),
                .bulk = {.tau = series(wavelengths, {0.9, 0.6}), .thickness = GlassThickness}};
    }

    Interface coating()
    {
        return {
          .front = {.t = series(wavelengths, {0.5, 0.6}), .r = series(wavelengths, {0.1, 0.2})},
          .back = {.t = series(wavelengths, {0.45, 0.55}), .r = series(wavelengths, {0.3, 0.25})}};
    }

    Bulk glassBulk()
    {
        return glass().bulk;
    }

    Assembly uncoatedPane()
    {
        return Assembly(uncoatedInterface(glass())).append(glassBulk(), uncoatedInterface(glass()));
    }

    Assembly coatedPane()
    {
        return Assembly(uncoatedInterface(glass())).append(glassBulk(), coating());
    }

    // The coating of the tests as it lies on the back side of its glass: rf = 0.1, 0.2 is seen
    // from the glass and rb = 0.3, 0.25 from the other side.
    Interface coatingOnBackSide()
    {
        auto result{coating()};
        result.coatedSide = Side::Back;
        return result;
    }
}   // namespace

TEST(CompoundProductConstruction, MonolithicClosedForm)
{
    const auto result{uncoatedPane().externalProperties()};

    // T = t^2 * tau / (1 - r^2 * tau^2), R = r + t^2 * r * tau^2 / (1 - r^2 * tau^2)
    const auto transmittance{[](const double rfl, const double tau) {
        return (1 - rfl) * (1 - rfl) * tau / (1 - rfl * rfl * tau * tau);
    }};
    const auto reflectance{[](const double rfl, const double tau) {
        return rfl + (1 - rfl) * (1 - rfl) * rfl * tau * tau / (1 - rfl * rfl * tau * tau);
    }};

    expectNear(
      result.Tf, {transmittance(0.04, 0.9), transmittance(0.05, 0.6)}, 1e-12);
    expectNear(result.Tb, result.Tf, 1e-12);
    expectNear(result.Rf, {reflectance(0.04, 0.9), reflectance(0.05, 0.6)}, 1e-12);
    expectNear(result.Rb, result.Rf, 1e-12);
}

TEST(CompoundProductConstruction, FlippedAssemblyIsTheProductSeenFromTheBack)
{
    const auto original{coatedPane().externalProperties()};
    const auto reversed{coatedPane().flipped().externalProperties()};

    expectNear(reversed, original.flipped(), 1e-12);
    expectNear(reversed.Tf, original.Tb, 1e-12);
    expectNear(reversed.Rf, original.Rb, 1e-12);
}

TEST(CompoundProductConstruction, FlippedDoesNotChangeTheAssembly)
{
    const auto pane{coatedPane()};
    const auto before{pane.externalProperties()};

    const auto reversed{pane.flipped()};

    expectNear(pane.externalProperties(), before, 1e-12);
    expectNear(reversed.flipped().externalProperties(), before, 1e-12);
}

// Two interfaces with different front and back transmittances and one bulk layer between them.
// D = 1 - rbA * rfB * tau^2
// Tf = tfA * tfB * tau / D,  Tb = tbA * tbB * tau / D
// Rf = rfA + tfA * tbA * rfB * tau^2 / D,  Rb = rbB + tfB * tbB * rbA * tau^2 / D
TEST(CompoundProductConstruction, JoinOfTwoInterfacesWithFourProperties)
{
    const std::vector<double> single{0.5};
    const Interface front{.front = {.t = series(single, {0.7}), .r = series(single, {0.1})},
                          .back = {.t = series(single, {0.6}), .r = series(single, {0.2})}};
    const Interface back{.front = {.t = series(single, {0.5}), .r = series(single, {0.3})},
                         .back = {.t = series(single, {0.4}), .r = series(single, {0.25})}};
    const Bulk between{.tau = series(single, {0.9}), .thickness = GlassThickness};

    const auto result{Assembly(front).append(between, back).externalProperties()};

    const auto denominator{1 - 0.2 * 0.3 * 0.81};
    expectNear(result.Tf, {0.7 * 0.5 * 0.9 / denominator}, 1e-12);
    expectNear(result.Tb, {0.6 * 0.4 * 0.9 / denominator}, 1e-12);
    expectNear(result.Rf, {0.1 + 0.7 * 0.6 * 0.3 * 0.81 / denominator}, 1e-12);
    expectNear(result.Rb, {0.25 + 0.5 * 0.4 * 0.2 * 0.81 / denominator}, 1e-12);
}

// A part that is known only by its external properties gives the same product as the same part
// given by its components.
TEST(CompoundProductConstruction, AssemblyAcceptsPartsKnownAsAWhole)
{
    const Bulk between{.tau = series(wavelengths, {0.97, 0.7}), .thickness = GlassThickness};
    const auto fromComponents{uncoatedPane().append(between, coatedPane()).externalProperties()};

    const auto fromWholeParts{Assembly(uncoatedPane().externalProperties())
                                .append(between, coatedPane().externalProperties())
                                .externalProperties()};

    expectNear(fromWholeParts, fromComponents, 1e-12);
}

// An assembly that is added as a part gives the same product as its components added one by one.
TEST(CompoundProductConstruction, AssemblyAcceptsAnAssemblyAsPart)
{
    const Bulk between{.tau = series(wavelengths, {0.97, 0.7}), .thickness = GlassThickness};

    const auto result{coatedPane().append(between, uncoatedPane()).externalProperties()};

    const auto expected{Assembly(uncoatedInterface(glass()))
                          .append(glassBulk(), coating())
                          .append(between, uncoatedInterface(glass()))
                          .append(glassBulk(), uncoatedInterface(glass()))
                          .externalProperties()};
    expectNear(result, expected, 1e-12);
}

// The components of an assembly are read back in the order in which they lie in the product.
TEST(CompoundProductConstruction, AssemblyShowsItsComponents)
{
    const auto pane{coatedPane()};

    expectNear(pane.front(), uncoatedInterface(glass()), 1e-12);
    ASSERT_EQ(pane.segments().size(), 1U);
    expectNear(pane.segments()[0].bulk.tau, glassBulk().tau, 1e-12);
    expectNear(pane.segments()[0].backInterface, coating(), 1e-12);
}

// The flipped pane starts with the coating seen from its other side.
TEST(CompoundProductConstruction, FlippedAssemblyShowsItsComponentsInReverseOrder)
{
    const auto flippedPane{coatedPane().flipped()};

    expectNear(flippedPane.front(), coating().flipped(), 1e-12);
    ASSERT_EQ(flippedPane.segments().size(), 1U);
    expectNear(flippedPane.segments()[0].bulk.tau, glassBulk().tau, 1e-12);
    expectNear(flippedPane.segments()[0].backInterface, uncoatedInterface(glass()), 1e-12);
}

// Nothing inside a part that is known only as a whole is known. It is one interface with the
// external properties of the part, and it has no segment.
TEST(CompoundProductConstruction, PartKnownAsAWholeIsOneInterface)
{
    const auto whole{coatedPane().externalProperties()};

    const Assembly part{whole};

    EXPECT_TRUE(part.segments().empty());
    expectNear(part.front().front.t, whole.Tf, 1e-12);
    expectNear(part.front().back.t, whole.Tb, 1e-12);
    expectNear(part.front().front.r, whole.Rf, 1e-12);
    expectNear(part.front().back.r, whole.Rb, 1e-12);
}

// An assembly that is added as a part keeps all its components.
TEST(CompoundProductConstruction, AddedAssemblyKeepsItsComponents)
{
    const auto laminate{coatedPane().append(glassBulk(), uncoatedPane())};

    ASSERT_EQ(laminate.segments().size(), 3U);
    expectNear(laminate.segments()[0].backInterface, coating(), 1e-12);
    expectNear(laminate.segments()[1].backInterface, uncoatedInterface(glass()), 1e-12);
    expectNear(laminate.segments()[2].backInterface, uncoatedInterface(glass()), 1e-12);
}

TEST(CompoundProductConstruction, AssemblyAddDoesNotChangeTheAssembly)
{
    const Assembly surface{uncoatedInterface(glass())};
    const auto before{surface.externalProperties()};

    const auto longer{surface.append(glassBulk(), coating())};

    expectNear(surface.externalProperties(), before, 1e-12);
    expectNear(longer.externalProperties(), coatedPane().externalProperties(), 1e-12);
}

TEST(CompoundProductConstruction, TwoIndexMatchedPanesEqualOneThickPane)
{
    const auto surface{uncoatedInterface(glass())};
    const auto two{Assembly(surface)
                     .append(glassBulk(), nonReflectingInterface(wavelengths))
                     .append(glassBulk(), surface)
                     .externalProperties()};
    const auto thick{Assembly(surface)
                       .append(glassBulk().atThickness(2.0 * GlassThickness), surface)
                       .externalProperties()};

    expectNear(two, thick, 1e-12);
}

// The glass of the tests is 6 thick. At twice the thickness the internal transmittance is
// squared, at half the thickness it is the square root. The result holds the new thickness, so
// that a second change needs no old thickness either.
TEST(CompoundProductConstruction, BulkAtAnotherThickness)
{
    const auto pane{glassBulk()};

    const auto thicker{pane.atThickness(12.0)};
    const auto thinner{pane.atThickness(3.0)};

    expectNear(pane.tau, {0.9, 0.6}, 1e-12);
    expectNear(thicker.tau, {0.81, 0.36}, 1e-12);
    expectNear(thinner.tau, {std::sqrt(0.9), std::sqrt(0.6)}, 1e-12);
    EXPECT_DOUBLE_EQ(thicker.thickness, 12.0);
    EXPECT_DOUBLE_EQ(thinner.thickness, 3.0);
    expectNear(thicker.atThickness(6.0).tau, pane.tau, 1e-12);
}

// A layer without a thickness cannot be changed to another thickness.
TEST(CompoundProductConstruction, BulkWithoutThicknessCannotChangeIt)
{
    const Bulk withoutThickness{.tau = glassBulk().tau, .thickness = 0.0};

    EXPECT_THROW((void)withoutThickness.atThickness(6.0), std::runtime_error);
    EXPECT_THROW((void)glassBulk().atThickness(-1.0), std::runtime_error);
}

TEST(CompoundProductConstruction, PartsAtDifferentWavelengthsThrow)
{
    const Bulk otherWavelengths{.tau = series({0.4, 0.7}, {0.9, 0.6}), .thickness = GlassThickness};
    const auto surface{uncoatedInterface(glass())};

    const auto pane{Assembly(surface).append(otherWavelengths, surface)};

    EXPECT_THROW((void)pane.externalProperties(), std::runtime_error);
}

TEST(CompoundProductConstruction, CommonWavelengths)
{
    const auto product{[](const std::vector<double> & lambdas) {
        const std::vector<double> zeros(lambdas.size(), 0.0);
        return ExternalProperties{.Tf = series(lambdas, zeros),
                                  .Tb = series(lambdas, zeros),
                                  .Rf = series(lambdas, zeros),
                                  .Rb = series(lambdas, zeros)};
    }};

    const auto result{commonWavelengths({product({0.3, 0.5, 0.7}), product({0.4, 0.5, 2.5})})};

    const std::vector<double> expected{0.3, 0.4, 0.5, 0.7, 2.5};
    EXPECT_EQ(result, expected);
}

///////////////////////////////////////////////////////////////////////////
/// Coated side of an interface
///////////////////////////////////////////////////////////////////////////

// Input:  coating on the back side, tf = 0.5, 0.6  tb = 0.45, 0.55  rf = 0.1, 0.2  rb = 0.3, 0.25
// Output: the same coating on the front side, front and back values exchanged
TEST(CompoundProductCoatedSide, FlippedExchangesTheCoatedSide)
{
    const auto flippedCoating{coatingOnBackSide().flipped()};

    ASSERT_TRUE(flippedCoating.coatedSide.has_value());
    EXPECT_EQ(flippedCoating.coatedSide.value(), Side::Front);
    expectNear(flippedCoating.front.t, {0.45, 0.55}, 1e-12);
    expectNear(flippedCoating.back.t, {0.5, 0.6}, 1e-12);
    expectNear(flippedCoating.front.r, {0.3, 0.25}, 1e-12);
    expectNear(flippedCoating.back.r, {0.1, 0.2}, 1e-12);
}

// Input:  coating on the back side, rf = 0.1, 0.2  rb = 0.3, 0.25
// Output: applied to the back side it is not changed, applied to the front side it is flipped
TEST(CompoundProductCoatedSide, ApplyToFlipsOnlyWhenTheSideDiffers)
{
    const auto onBack{coatingOnBackSide().applyTo(Side::Back).interface};
    const auto onFront{coatingOnBackSide().applyTo(Side::Front).interface};

    EXPECT_EQ(onBack.coatedSide.value(), Side::Back);
    expectNear(onBack.front.r, {0.1, 0.2}, 1e-12);
    expectNear(onBack.back.r, {0.3, 0.25}, 1e-12);
    EXPECT_EQ(onFront.coatedSide.value(), Side::Front);
    expectNear(onFront.front.r, {0.3, 0.25}, 1e-12);
    expectNear(onFront.back.r, {0.1, 0.2}, 1e-12);
}

// Input:  the coating of the tests without a coated side, rf = 0.1, 0.2  rb = 0.3, 0.25
// Output: not changed for either side
TEST(CompoundProductCoatedSide, InterfaceWithoutCoatedSideIsNeverFlipped)
{
    const auto onFront{coating().applyTo(Side::Front).interface};
    const auto onBack{coating().applyTo(Side::Back).interface};

    EXPECT_FALSE(onFront.coatedSide.has_value());
    expectNear(onFront, coating(), 1e-12);
    expectNear(onBack, coating(), 1e-12);
}

// Input:  coating on the back side, rf = 0.1, 0.2  rb = 0.3, 0.25
// Output: as the first interface of an assembly it lies on the front side of the glass behind
//         it: rf = 0.3, 0.25  rb = 0.1, 0.2
TEST(CompoundProductCoatedSide, AssemblyStartsWithTheCoatingOnTheFrontSide)
{
    const auto pane{Assembly(coatingOnBackSide()).append(glassBulk(), uncoatedInterface(glass()))};

    EXPECT_EQ(pane.front().coatedSide.value(), Side::Front);
    expectNear(pane.front().front.r, {0.3, 0.25}, 1e-12);
    expectNear(pane.front().back.r, {0.1, 0.2}, 1e-12);
}

// Input:  the same coating given as it lies on the front side, rf = 0.3, 0.25  rb = 0.1, 0.2
// Output: added with a bulk layer it lies on the back side of that layer: rf = 0.1, 0.2
//         rb = 0.3, 0.25
TEST(CompoundProductCoatedSide, AddPlacesTheCoatingOnTheBackSide)
{
    const auto onFrontSide{coatingOnBackSide().flipped()};

    const auto pane{Assembly(uncoatedInterface(glass())).append(glassBulk(), onFrontSide)};

    const auto & placed{pane.segments()[0].backInterface};
    EXPECT_EQ(placed.coatedSide.value(), Side::Back);
    expectNear(placed.front.r, {0.1, 0.2}, 1e-12);
    expectNear(placed.back.r, {0.3, 0.25}, 1e-12);
}

// A pane with the coating on its back side is the same product, whether the coating is given as
// it lies on a back side or as it lies on a front side.
TEST(CompoundProductCoatedSide, ProductDoesNotDependOnTheSideTheCoatingWasGivenWith)
{
    const auto surface{uncoatedInterface(glass())};

    const auto fromBackSide{Assembly(surface).append(glassBulk(), coatingOnBackSide())};
    const auto fromFrontSide{Assembly(surface).append(glassBulk(), coatingOnBackSide().flipped())};

    expectNear(fromFrontSide.externalProperties(), fromBackSide.externalProperties(), 1e-12);
    expectNear(fromBackSide.externalProperties(), coatedPane().externalProperties(), 1e-12);
}

// Laminate: surface, glass, interface without reflection, interlayer, coating, glass, surface.
// The coating lies on the front side of the back pane. It starts the assembly of the back pane,
// and the back pane is added as a part. The expected product is written with the coating of the
// tests without a coated side, turned by hand.
TEST(CompoundProductCoatedSide, CoatingOnTheFrontSideOfTheBackPane)
{
    const Bulk interlayer{.tau = series(wavelengths, {0.97, 0.7}),
                          .thickness = InterlayerThickness};
    const auto surface{uncoatedInterface(glass())};
    const auto frontPane{
      Assembly(surface).append(glassBulk(), nonReflectingInterface(wavelengths))};

    const auto backPane{Assembly(coatingOnBackSide()).append(glassBulk(), surface)};
    const auto laminate{frontPane.append(interlayer, backPane)};

    const auto expected{Assembly(surface)
                          .append(glassBulk(), nonReflectingInterface(wavelengths))
                          .append(interlayer, coating().flipped())
                          .append(glassBulk(), surface)
                          .externalProperties()};
    expectNear(laminate.externalProperties(), expected, 1e-12);
}

// The flipped assembly is the product seen from the back, also when its coating has a coated
// side.
TEST(CompoundProductCoatedSide, FlippedAssemblyKeepsTheCoatingWhereItLies)
{
    const auto pane{Assembly(uncoatedInterface(glass())).append(glassBulk(), coatingOnBackSide())};

    const auto reversed{pane.flipped()};

    EXPECT_EQ(reversed.front().coatedSide.value(), Side::Front);
    expectNear(reversed.externalProperties(), pane.externalProperties().flipped(), 1e-12);
    expectNear(reversed.flipped().externalProperties(), pane.externalProperties(), 1e-12);
}

// The deconstruction of a coating sets the side on which the coating lies in the measured pane.
TEST(CompoundProductCoatedSide, DeconstructCoatingSetsTheCoatedSide)
{
    const auto surface{uncoatedInterface(glass())};
    const auto coatedOnBack{Assembly(surface).append(glassBulk(), coating()).externalProperties()};
    const auto coatedOnFront{Assembly(coating()).append(glassBulk(), surface).externalProperties()};

    const auto backCoating{coatedOnBack.deconstructCoating(glass(), Side::Back).value};
    const auto frontCoating{coatedOnFront.deconstructCoating(glass(), Side::Front).value};

    EXPECT_EQ(backCoating.coatedSide.value(), Side::Back);
    EXPECT_EQ(frontCoating.coatedSide.value(), Side::Front);
}

// A coating that was deconstructed from a pane coated on the back side is used on the front side
// of the same glass. The product is the measured pane seen from the back.
TEST(CompoundProductCoatedSide, DeconstructedCoatingIsUsedOnTheOtherSide)
{
    const auto surface{uncoatedInterface(glass())};
    const auto coatedOnBack{Assembly(surface).append(glassBulk(), coating()).externalProperties()};
    const auto backCoating{coatedOnBack.deconstructCoating(glass(), Side::Back).value};

    const auto coatedOnFront{
      Assembly(backCoating).append(glassBulk(), surface).externalProperties()};

    expectNear(coatedOnFront, coatedOnBack.flipped(), 1e-9);
}

// A known back part that is one interface lies on the back side of the bulk layer in front of
// it. The coating is given as it lies on a front side, and the removal still finds the bare
// front surface: t = 0.96, 0.95  r = 0.04, 0.05.
TEST(CompoundProductCoatedSide, KnownBackPartOfOneInterfaceLiesOnTheBackSide)
{
    const auto measured{
      Assembly(uncoatedInterface(glass())).append(glassBulk(), coating()).externalProperties()};
    const auto givenForFrontSide{coatingOnBackSide().flipped()};

    const auto surface{
      measured.deconstructPartInFrontOf(glassBulk(), Assembly(givenForFrontSide)).value};

    expectNear(surface.Tf, {0.96, 0.95}, 1e-9);
    expectNear(surface.Rf, {0.04, 0.05}, 1e-9);
    expectNear(surface.Rb, {0.04, 0.05}, 1e-9);
}

// Laminate: surface, glass, interface without reflection, interlayer, coating, glass, surface.
// The coating lies on the back pane. Its values in the laminate: tf = 0.5, 0.6  tb = 0.45, 0.55
// rf = 0.1, 0.2 (seen from the interlayer)  rb = 0.3, 0.25 (seen from the glass of the back pane).
// Output: the same values, and the coated side Front (the front side of the back pane).
TEST(CompoundProductCoatedSide, EmbeddedCoatingOnTheBackPane)
{
    const Bulk interlayer{.tau = series(wavelengths, {0.97, 0.7}),
                          .thickness = InterlayerThickness};
    const auto surface{uncoatedInterface(glass())};
    const auto laminate{Assembly(surface)
                          .append(glassBulk(), nonReflectingInterface(wavelengths))
                          .append(interlayer, coating())
                          .append(glassBulk(), surface)
                          .externalProperties()};

    const auto result{
      laminate.deconstructEmbeddedCoating(glass(), glass(), interlayer, Side::Back).value};

    EXPECT_EQ(result.coatedSide.value(), Side::Front);
    expectNear(result.front.t, {0.5, 0.6}, 1e-9);
    expectNear(result.back.t, {0.45, 0.55}, 1e-9);
    expectNear(result.front.r, {0.1, 0.2}, 1e-9);
    expectNear(result.back.r, {0.3, 0.25}, 1e-9);
}

// Laminate: surface, glass, coating, interlayer, interface without reflection, glass, surface.
// The coating lies on the front pane, which is the default. Its values in the laminate:
// tf = 0.5, 0.6  tb = 0.45, 0.55  rf = 0.1, 0.2 (seen from the glass of the front pane)
// rb = 0.3, 0.25 (seen from the interlayer).
// Output: the same values, and the coated side Back (the back side of the front pane).
TEST(CompoundProductCoatedSide, EmbeddedCoatingOnTheFrontPaneIsTheDefault)
{
    const Bulk interlayer{.tau = series(wavelengths, {0.97, 0.7}),
                          .thickness = InterlayerThickness};
    const auto surface{uncoatedInterface(glass())};
    const auto laminate{Assembly(surface)
                          .append(glassBulk(), coating())
                          .append(interlayer, nonReflectingInterface(wavelengths))
                          .append(glassBulk(), surface)
                          .externalProperties()};

    const auto result{laminate.deconstructEmbeddedCoating(glass(), glass(), interlayer).value};

    EXPECT_EQ(result.coatedSide.value(), Side::Back);
    expectNear(result.front.t, {0.5, 0.6}, 1e-9);
    expectNear(result.back.t, {0.45, 0.55}, 1e-9);
    expectNear(result.front.r, {0.1, 0.2}, 1e-9);
    expectNear(result.back.r, {0.3, 0.25}, 1e-9);
}

// Laminate: surface, glass, interface without reflection, interlayer, coating, glass, surface.
// The coating lies on the front side of the back pane. The caller places it with applyTo,
// and append stores it as it is. The product is the same as with the back pane written as an
// assembly of its own.
TEST(CompoundProductCoatedSide, PlacedInterfaceIsNotPlacedAgainByAdd)
{
    const Bulk interlayer{.tau = series(wavelengths, {0.97, 0.7}),
                          .thickness = InterlayerThickness};
    const auto surface{uncoatedInterface(glass())};
    const auto frontPane{
      Assembly(surface).append(glassBulk(), nonReflectingInterface(wavelengths))};

    const auto inOneChain{frontPane.append(interlayer, coatingOnBackSide().applyTo(Side::Front))
                            .append(glassBulk(), surface)};

    const auto backPane{Assembly(coatingOnBackSide()).append(glassBulk(), surface)};
    const auto & placed{inOneChain.segments()[1].backInterface};
    EXPECT_EQ(placed.coatedSide.value(), Side::Front);
    expectNear(placed.front.r, {0.3, 0.25}, 1e-12);
    expectNear(placed.back.r, {0.1, 0.2}, 1e-12);
    expectNear(inOneChain.externalProperties(),
               frontPane.append(interlayer, backPane).externalProperties(),
               1e-12);
}

// Input:  coating on the back side, rf = 0.1, 0.2  rb = 0.3, 0.25, placed on the back side
// Output: as the first interface of an assembly it is stored as it is, not on the front side
TEST(CompoundProductCoatedSide, PlacedInterfaceIsNotPlacedAgainByTheConstructor)
{
    const Assembly part{coatingOnBackSide().applyTo(Side::Back)};

    EXPECT_EQ(part.front().coatedSide.value(), Side::Back);
    expectNear(part.front().front.r, {0.1, 0.2}, 1e-12);
    expectNear(part.front().back.r, {0.3, 0.25}, 1e-12);
}
