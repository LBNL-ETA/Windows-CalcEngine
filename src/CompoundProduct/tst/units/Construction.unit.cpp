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

    // The glass of the tests with its medium stated.
    Monolithic glassPane()
    {
        auto result{glass()};
        result.bulk.medium = Medium::Glass;
        return result;
    }

    Bulk pvb()
    {
        return {.tau = series(wavelengths, {0.97, 0.7}),
                .thickness = InterlayerThickness,
                .medium = Medium::PVB};
    }

    // The coating of the tests between two media. frontMedium is in front of it: rf = 0.1, 0.2
    // is seen from frontMedium and rb = 0.3, 0.25 from backMedium.
    Interface coatingBetween(const Medium frontMedium, const Medium backMedium)
    {
        auto result{coating()};
        result.front.medium = frontMedium;
        result.back.medium = backMedium;
        return result;
    }

    // Front pane of a laminate: surface to the air, glass, interface to the PVB without
    // reflection.
    Assembly frontPaneOfLaminate()
    {
        return Assembly(uncoatedInterface(glassPane()))
          .append(glassPane().bulk,
                  nonReflectingInterface(wavelengths, Medium::Glass, Medium::PVB));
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
                       .append(glassBulk().atThickness(2.0 * GlassThickness).value, surface)
                       .externalProperties()};

    expectNear(two, thick, 1e-12);
}

// The glass of the tests is 6 thick. At twice the thickness the internal transmittance is
// squared, at half the thickness it is the square root. The result holds the new thickness, so
// that a second change needs no old thickness either.
TEST(CompoundProductConstruction, BulkAtAnotherThickness)
{
    const auto pane{glassBulk()};

    const auto thicker{pane.atThickness(12.0).value};
    const auto thinner{pane.atThickness(3.0).value};

    expectNear(pane.tau, {0.9, 0.6}, 1e-12);
    expectNear(thicker.tau, {0.81, 0.36}, 1e-12);
    expectNear(thinner.tau, {std::sqrt(0.9), std::sqrt(0.6)}, 1e-12);
    EXPECT_DOUBLE_EQ(thicker.thickness, 12.0);
    EXPECT_DOUBLE_EQ(thinner.thickness, 3.0);
    expectNear(thicker.atThickness(6.0).value.tau, pane.tau, 1e-12);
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
/// Media of an interface
///////////////////////////////////////////////////////////////////////////

// Input:  coating between glass (front) and air (back), rf = 0.1, 0.2  rb = 0.3, 0.25
// Output: flipped, air is in front and glass behind, and the two sides are exchanged
TEST(CompoundProductMedium, FlippedExchangesTheMedia)
{
    const auto flippedCoating{coatingBetween(Medium::Glass, Medium::Air).flipped()};

    EXPECT_EQ(flippedCoating.front.medium.value(), Medium::Air);
    EXPECT_EQ(flippedCoating.back.medium.value(), Medium::Glass);
    expectNear(flippedCoating.front.t, {0.45, 0.55}, 1e-12);
    expectNear(flippedCoating.back.t, {0.5, 0.6}, 1e-12);
    expectNear(flippedCoating.front.r, {0.3, 0.25}, 1e-12);
    expectNear(flippedCoating.back.r, {0.1, 0.2}, 1e-12);
}

// The coating is given with air in front and glass behind. It is appended behind glass, so that
// it is turned: glass is in front of it and rf = 0.1, 0.2 is the reflectance seen from the glass.
TEST(CompoundProductMedium, AppendTurnsAnInterfaceThatIsGivenFromItsOtherSide)
{
    const auto givenFromTheAir{coatingBetween(Medium::Glass, Medium::Air).flipped()};

    const auto pane{
      Assembly(uncoatedInterface(glassPane())).append(glassPane().bulk, givenFromTheAir)};

    const auto & placed{pane.segments().front().backInterface};
    EXPECT_EQ(placed.front.medium.value(), Medium::Glass);
    EXPECT_EQ(placed.back.medium.value(), Medium::Air);
    expectNear(placed.front.r, {0.1, 0.2}, 1e-12);
    expectNear(placed.back.r, {0.3, 0.25}, 1e-12);
}

// The first interface of an assembly is given with glass in front and air behind. The first
// append brings glass behind it, so that it is turned: rf = 0.3, 0.25 is seen from the air.
TEST(CompoundProductMedium, FirstInterfaceIsTurnedByTheFirstAppend)
{
    const auto pane{Assembly(coatingBetween(Medium::Glass, Medium::Air))
                      .append(glassPane().bulk, uncoatedInterface(glassPane()))};

    EXPECT_EQ(pane.front().front.medium.value(), Medium::Air);
    EXPECT_EQ(pane.front().back.medium.value(), Medium::Glass);
    expectNear(pane.front().front.r, {0.3, 0.25}, 1e-12);
    expectNear(pane.front().back.r, {0.1, 0.2}, 1e-12);
}

// The product is the same from whichever side the coating is given.
TEST(CompoundProductMedium, ProductDoesNotDependOnTheSideTheCoatingIsGivenFrom)
{
    const auto surface{uncoatedInterface(glassPane())};
    const auto coatingOnGlass{coatingBetween(Medium::Glass, Medium::Air)};

    const auto given{Assembly(surface).append(glassPane().bulk, coatingOnGlass)};
    const auto givenFlipped{Assembly(surface).append(glassPane().bulk, coatingOnGlass.flipped())};

    expectNear(given.externalProperties(), givenFlipped.externalProperties(), 1e-12);
}

// The surface of a pane is given with air in front and glass behind. As the last interface of a
// pane it is turned, so that the glass is in front of it.
TEST(CompoundProductMedium, BareSurfaceIsTurnedAtTheBackOfAPane)
{
    const auto surface{uncoatedInterface(glassPane())};

    const auto pane{Assembly(surface).append(glassPane().bulk, surface)};

    EXPECT_EQ(pane.front().front.medium.value(), Medium::Air);
    EXPECT_EQ(pane.segments().front().backInterface.front.medium.value(), Medium::Glass);
    EXPECT_EQ(pane.segments().front().backInterface.back.medium.value(), Medium::Air);
}

// Laminate: surface, glass, interface without reflection, PVB, coating, glass, surface. The
// coating lies on the back pane. It is given with glass in front and PVB behind, and the
// laminate is written in one chain. The coating is turned: PVB is in front of it.
TEST(CompoundProductMedium, CoatingOnTheBackPaneIsWrittenInOneChain)
{
    const auto surface{uncoatedInterface(glassPane())};
    const auto coatingOnGlass{coatingBetween(Medium::Glass, Medium::PVB)};

    const auto laminate{
      frontPaneOfLaminate().append(pvb(), coatingOnGlass).append(glassPane().bulk, surface)};

    const auto & placed{laminate.segments()[1].backInterface};
    EXPECT_EQ(placed.front.medium.value(), Medium::PVB);
    EXPECT_EQ(placed.back.medium.value(), Medium::Glass);
    expectNear(placed.front.r, {0.3, 0.25}, 1e-12);
    expectNear(placed.back.r, {0.1, 0.2}, 1e-12);
    expectNear(laminate.externalProperties(),
               frontPaneOfLaminate()
                 .append(pvb(), coatingOnGlass.flipped())
                 .append(glassPane().bulk, surface)
                 .externalProperties(),
               1e-12);
}

// A bulk layer that is appended alone is followed by an interface without reflection.
// Input:  glass of the tests (tau = 0.9, 0.6), medium Glass
// Output: one segment; its interface has t = 1, r = 0 on both sides, Glass in front of it and
//         no medium behind it
TEST(CompoundProductAppendBulk, BulkAloneIsFollowedByAnInterfaceWithoutReflection)
{
    const auto part{Assembly(uncoatedInterface(glassPane())).append(glassPane().bulk)};

    ASSERT_EQ(part.segments().size(), 1u);
    const auto & last{part.segments().front().backInterface};
    expectNear(last.front.t, {1.0, 1.0}, 1e-12);
    expectNear(last.front.r, {0.0, 0.0}, 1e-12);
    expectNear(last.back.t, {1.0, 1.0}, 1e-12);
    expectNear(last.back.r, {0.0, 0.0}, 1e-12);
    EXPECT_EQ(last.front.medium.value(), Medium::Glass);
    EXPECT_FALSE(last.back.medium.has_value());
}

// Laminate: surface, glass, PVB, glass, surface. The chain without the two interfaces between
// glass and PVB gives the laminate of the chain in which they are written.
TEST(CompoundProductAppendBulk, LaminateWithoutWrittenInterfaces)
{
    const auto surface{uncoatedInterface(glassPane())};
    const auto glassToPvb{nonReflectingInterface(wavelengths, Medium::Glass, Medium::PVB)};

    const auto laminate{Assembly(surface)
                          .append(glassPane().bulk)
                          .append(pvb())
                          .append(glassPane().bulk, surface)};

    ASSERT_EQ(laminate.segments().size(), 3u);
    expectNear(laminate.externalProperties(),
               Assembly(surface)
                 .append(glassPane().bulk, glassToPvb)
                 .append(pvb(), glassToPvb)
                 .append(glassPane().bulk, surface)
                 .externalProperties(),
               1e-12);
}

// A reduction of the thickness is not reliable where the layer absorbs strongly (Optics 5.1).
// Input:  bulk layer with tau = 0.9, 0.3 and 0.0 at the thickness 6
// Output: at the thickness 3 one warning, at the wavelength with tau = 0.3: it is below the
//         limit 0.328 and the layer is not opaque there. At the thickness 12 no warning.
TEST(CompoundProductThickness, ReductionWarnsWhereTheLayerAbsorbsStrongly)
{
    const std::vector<double> lambdas{0.4, 0.5, 0.6};
    const Bulk layer{.tau = series(lambdas, {0.9, 0.3, 0.0}), .thickness = 6.0};

    const auto thinner{layer.atThickness(3.0)};
    const auto thicker{layer.atThickness(12.0)};

    ASSERT_EQ(thinner.diagnostics.size(), 1u);
    EXPECT_NEAR(thinner.diagnostics.front().wavelength, 0.5, 1e-12);
    EXPECT_EQ(thinner.diagnostics.front().warning, Warning::InsensitiveThicknessReduction);
    EXPECT_NEAR(thinner.value.tau[1].value(), std::sqrt(0.3), 1e-12);
    EXPECT_TRUE(thicker.diagnostics.empty());
}

// The limit of the warning is the sensitivity threshold of the tolerances.
TEST(CompoundProductThickness, ReductionWarningFollowsTheTolerances)
{
    const std::vector<double> lambdas{0.4, 0.5, 0.6};
    const Bulk layer{.tau = series(lambdas, {0.9, 0.3, 0.0}), .thickness = 6.0};

    const auto result{layer.atThickness(3.0, Tolerances{.sensitivityThreshold = 0.0})};

    EXPECT_TRUE(result.diagnostics.empty());
}

// A coating that was determined between glass and air cannot lie next to PVB.
TEST(CompoundProductMedium, InterfaceCannotBeUsedBetweenOtherMedia)
{
    const auto coatingToAir{coatingBetween(Medium::Glass, Medium::Air)};

    EXPECT_THROW(std::ignore = frontPaneOfLaminate().append(pvb(), coatingToAir),
                 std::runtime_error);
    EXPECT_THROW(std::ignore = Assembly(coatingToAir).append(pvb(), coatingToAir),
                 std::runtime_error);
}

// An assembly of several components is checked but never turned. The back pane is written with
// its surface to the air first. Behind PVB it does not fit. Flipped by the caller it fits.
TEST(CompoundProductMedium, AssemblyOfSeveralComponentsIsNotTurned)
{
    const auto backPaneFromItsBack{
      Assembly(uncoatedInterface(glassPane()))
        .append(glassPane().bulk, coatingBetween(Medium::Glass, Medium::PVB))};

    EXPECT_THROW(std::ignore = frontPaneOfLaminate().append(pvb(), backPaneFromItsBack),
                 std::runtime_error);
    EXPECT_NO_THROW(std::ignore =
                      frontPaneOfLaminate().append(pvb(), backPaneFromItsBack.flipped()));
}

// An interface without media and a part that is known only as a whole are not checked. They are
// stored as they are given.
TEST(CompoundProductMedium, PartsWithoutMediaAreNotChecked)
{
    const auto measuredPane{uncoatedPane().externalProperties()};

    const auto withInterface{frontPaneOfLaminate().append(pvb(), coating())};
    const auto withWhole{frontPaneOfLaminate().append(pvb(), measuredPane)};

    expectNear(withInterface.segments()[1].backInterface.front.r, {0.1, 0.2}, 1e-12);
    expectNear(withWhole.segments()[1].backInterface.front.r, measuredPane.Rf, 1e-12);
    EXPECT_FALSE(withWhole.segments()[1].backInterface.front.medium.has_value());
}

// An interface with the same medium on both sides is stored as it is given.
TEST(CompoundProductMedium, InterfaceBetweenEqualMediaIsStoredAsGiven)
{
    const auto inside{coatingBetween(Medium::PVB, Medium::PVB)};

    const auto asGiven{frontPaneOfLaminate().append(pvb(), inside)};
    const auto asFlipped{frontPaneOfLaminate().append(pvb(), inside.flipped())};

    expectNear(asGiven.segments()[1].backInterface.front.r, {0.1, 0.2}, 1e-12);
    expectNear(asFlipped.segments()[1].backInterface.front.r, {0.3, 0.25}, 1e-12);
}

// The deconstruction of a coating sets the media between which the coating lies.
TEST(CompoundProductMedium, DeconstructCoatingSetsTheMedia)
{
    const auto surface{uncoatedInterface(glassPane())};
    const auto bulk{glassPane().bulk};
    const auto coatedOnBack{Assembly(surface).append(bulk, coating()).externalProperties()};
    const auto coatedOnFront{Assembly(coating()).append(bulk, surface).externalProperties()};

    const auto backCoating{coatedOnBack.deconstructCoating(glassPane(), Side::Back).value};
    const auto frontCoating{coatedOnFront.deconstructCoating(glassPane(), Side::Front).value};

    EXPECT_EQ(backCoating.front.medium.value(), Medium::Glass);
    EXPECT_EQ(backCoating.back.medium.value(), Medium::Air);
    EXPECT_EQ(frontCoating.front.medium.value(), Medium::Air);
    EXPECT_EQ(frontCoating.back.medium.value(), Medium::Glass);
}

// A coating that was deconstructed from a pane coated on the back side is used on the front side
// of the same glass. The product is the measured pane seen from the back.
TEST(CompoundProductMedium, DeconstructedCoatingIsUsedOnTheOtherSide)
{
    const auto surface{uncoatedInterface(glassPane())};
    const auto bulk{glassPane().bulk};
    const auto coatedOnBack{Assembly(surface).append(bulk, coating()).externalProperties()};
    const auto backCoating{coatedOnBack.deconstructCoating(glassPane(), Side::Back).value};

    const auto coatedOnFront{Assembly(backCoating).append(bulk, surface).externalProperties()};

    expectNear(coatedOnFront, coatedOnBack.flipped(), 1e-9);
}

// A known part of one interface is turned by a deconstruction in the same way as by append. The
// coating is given with air in front, and the removal still finds the bare front surface:
// t = 0.96, 0.95  r = 0.04, 0.05.
TEST(CompoundProductMedium, KnownPartOfOneInterfaceIsTurnedByTheDeconstruction)
{
    const auto bulk{glassPane().bulk};
    const auto coatingOnGlass{coatingBetween(Medium::Glass, Medium::Air)};
    const auto measured{
      Assembly(uncoatedInterface(glassPane())).append(bulk, coatingOnGlass).externalProperties()};

    const auto surface{
      measured.deconstructPartInFrontOf(bulk, Assembly(coatingOnGlass.flipped())).value};

    expectNear(surface.Tf, {0.96, 0.95}, 1e-9);
    expectNear(surface.Rf, {0.04, 0.05}, 1e-9);
    expectNear(surface.Rb, {0.04, 0.05}, 1e-9);
}

// A known part whose media do not fit the bulk layer is refused by a deconstruction.
TEST(CompoundProductMedium, DeconstructionRefusesAKnownPartBetweenOtherMedia)
{
    const auto measured{uncoatedPane().externalProperties()};
    const Assembly coatingInLaminate{coatingBetween(Medium::PVB, Medium::PVB)};

    EXPECT_THROW(std::ignore =
                   measured.deconstructPartInFrontOf(glassPane().bulk, coatingInLaminate),
                 std::runtime_error);
    EXPECT_THROW(std::ignore = measured.deconstructPartBehind(coatingInLaminate, glassPane().bulk),
                 std::runtime_error);
}

// Laminate: surface, glass, interface without reflection, PVB, coating, glass, surface.
// The coating lies on the back pane. Its values in the laminate: tf = 0.5, 0.6  tb = 0.45, 0.55
// rf = 0.1, 0.2 (seen from the PVB)  rb = 0.3, 0.25 (seen from the glass of the back pane).
// Output: the same values, with PVB in front of the coating and glass behind it.
TEST(CompoundProductMedium, EmbeddedCoatingOnTheBackPane)
{
    const auto laminate{frontPaneOfLaminate()
                          .append(pvb(), coatingBetween(Medium::PVB, Medium::Glass))
                          .append(glassPane().bulk, uncoatedInterface(glassPane()))
                          .externalProperties()};

    const auto result{
      laminate.deconstructEmbeddedCoating(glassPane(), glassPane(), pvb(), Side::Back).value};

    EXPECT_EQ(result.front.medium.value(), Medium::PVB);
    EXPECT_EQ(result.back.medium.value(), Medium::Glass);
    expectNear(result.front.t, {0.5, 0.6}, 1e-9);
    expectNear(result.back.t, {0.45, 0.55}, 1e-9);
    expectNear(result.front.r, {0.1, 0.2}, 1e-9);
    expectNear(result.back.r, {0.3, 0.25}, 1e-9);
}

// Laminate: surface, glass, coating, PVB, interface without reflection, glass, surface.
// The coating lies on the front pane, which is the default. Its values in the laminate:
// tf = 0.5, 0.6  tb = 0.45, 0.55  rf = 0.1, 0.2 (seen from the glass of the front pane)
// rb = 0.3, 0.25 (seen from the PVB).
// Output: the same values, with glass in front of the coating and PVB behind it.
TEST(CompoundProductMedium, EmbeddedCoatingOnTheFrontPaneIsTheDefault)
{
    const auto surface{uncoatedInterface(glassPane())};
    const auto laminate{
      Assembly(surface)
        .append(glassPane().bulk, coatingBetween(Medium::Glass, Medium::PVB))
        .append(pvb(), nonReflectingInterface(wavelengths, Medium::PVB, Medium::Glass))
        .append(glassPane().bulk, surface)
        .externalProperties()};

    const auto result{laminate.deconstructEmbeddedCoating(glassPane(), glassPane(), pvb()).value};

    EXPECT_EQ(result.front.medium.value(), Medium::Glass);
    EXPECT_EQ(result.back.medium.value(), Medium::PVB);
    expectNear(result.front.t, {0.5, 0.6}, 1e-9);
    expectNear(result.back.t, {0.45, 0.55}, 1e-9);
    expectNear(result.front.r, {0.1, 0.2}, 1e-9);
    expectNear(result.back.r, {0.3, 0.25}, 1e-9);
}

// The results of the deconstructions carry the medium of their bulk layer: glass for an
// uncoated pane, PVB for an interlayer, and the given medium for the general function.
TEST(CompoundProductMedium, DeconstructedBulkLayersCarryTheirMedium)
{
    const auto pane{uncoatedPane().externalProperties()};
    const auto surface{uncoatedInterface(glassPane())};
    const auto backPane{Assembly(nonReflectingInterface(wavelengths, Medium::PVB, Medium::Glass))
                          .append(glassPane().bulk, surface)};
    const auto laminate{frontPaneOfLaminate().append(pvb(), backPane).externalProperties()};

    const auto monolithic{pane.deconstructMonolithic(GlassThickness).value};
    const auto interlayer{
      laminate.deconstructInterlayer(glassPane(), glassPane(), InterlayerThickness).value};
    const auto general{
      laminate.deconstructBulk(frontPaneOfLaminate(), backPane, InterlayerThickness, Medium::PVB)
        .value};

    EXPECT_EQ(monolithic.bulk.medium.value(), Medium::Glass);
    EXPECT_EQ(interlayer.medium.value(), Medium::PVB);
    EXPECT_EQ(general.medium.value(), Medium::PVB);
    expectNear(general.tau, pvb().tau, 1e-9);
}

// A bulk layer at another thickness keeps its medium.
TEST(CompoundProductMedium, BulkAtAnotherThicknessKeepsItsMedium)
{
    EXPECT_EQ(pvb().atThickness(1.52).value.medium.value(), Medium::PVB);
}
