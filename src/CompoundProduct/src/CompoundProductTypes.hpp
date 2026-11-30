#pragma once

#include <optional>
#include <string>
#include <vector>

#include <WCECommon.hpp>

namespace CompoundProduct
{
    enum class Warning
    {
        OpaqueLayer,
        OpaqueSubstrate,
        NoData,
        UnphysicalClamped,
        InsensitiveCoatingSubstrateSide,
        InsensitiveCoatingInterlayerSide,
        InsensitiveInterlayer
    };

    //! \brief One warning at one wavelength.
    struct Diagnostic
    {
        double wavelength{0};
        Warning warning{Warning::NoData};
    };

    //! \brief Limits used to decide when a measured value does not carry enough information.
    struct Tolerances
    {
        //! Measured values below this limit are treated as zero.
        double limitOfDetection{0.001};
        //! Internal transmittance below which a coating reflectance behind it is not reliable.
        double sensitivityThreshold{0.328};
        //! Internal transmittance of the panes below which interlayer result is not reliable.
        double interlayerSensitivityThreshold{0.34};
        //! Results outside of the range from zero to one are moved to the closest limit.
        bool clampToPhysical{true};
    };

    //! \brief Result of a calculation together with warnings raised at single wavelengths.
    template<typename Value>
    struct WithDiagnostics
    {
        Value value;
        std::vector<Diagnostic> diagnostics;
    };

    enum class ReflectanceChoice
    {
        Front,
        Back,
        Average
    };

    //! \brief Bulk material between two interfaces.
    //!
    //! tau is the internal transmittance for one pass through the layer. thickness is the
    //! thickness of the layer for which tau holds. Its unit is free, but a new thickness must
    //! be given in the same unit. Construction and deconstruction use tau only.
    struct Bulk
    {
        FenestrationCommon::CSeries tau;
        double thickness;

        //! \brief The same material at another thickness.
        //!
        //! Throws std::runtime_error if the thickness of this layer is not positive or if
        //! newThickness is negative. This layer is not changed.
        [[nodiscard]] Bulk atThickness(double newThickness) const;
    };

    struct PlacedInterface;

    //! \brief One side of an interface.
    //!
    //! t is the transmittance and r the reflectance of the interface for light that arrives at
    //! this side.
    struct InterfaceSide
    {
        FenestrationCommon::CSeries t;
        FenestrationCommon::CSeries r;
    };

    //! \brief Internal properties of one interface.
    //!
    //! front holds the transmittance and the reflectance for light that travels from the front
    //! of the product to the back. back holds the same for light that travels in the opposite
    //! direction. Small letters are used for internal properties.
    //!
    //! coatedSide is the side of its substrate on which the interface lies, as the two sides
    //! are given. Front means that the substrate is behind the interface, Back that
    //! the substrate is in front of it. A deconstruction of a coating sets it. It is empty for
    //! an interface that has no substrate side: a bare surface, an interface that does not
    //! reflect, an interface between two thick layers, or values that are given directly.
    struct Interface
    {
        InterfaceSide front;
        InterfaceSide back;
        std::optional<FenestrationCommon::Side> coatedSide{};

        //! \brief The same interface seen from its other side. The coated side is exchanged too.
        [[nodiscard]] Interface flipped() const;

        //! \brief The same interface as it lies on the given side of its substrate.
        //!
        //! The interface is flipped if its coated side differs from the given side. An
        //! interface without a coated side is returned as it is. The result is a
        //! PlacedInterface, which an assembly does not place again.
        [[nodiscard]] PlacedInterface applyTo(FenestrationCommon::Side side) const;
    };

    //! \brief An interface that the caller has placed on one side of its substrate.
    //!
    //! Result of Interface::applyTo. An assembly stores it as it is and does not place it
    //! again.
    struct PlacedInterface
    {
        Interface interface;
    };

    struct Monolithic;
    class Assembly;

    //! \brief Properties of a whole product, or of a part of it, at normal incidence.
    //!
    //! Tf is the transmittance and Rf the reflectance for light that enters at the front. Tb and
    //! Rb are the same for light that enters at the back. A product that was measured with one
    //! transmittance has the same spectrum in Tf and Tb. Capital letters are used for external
    //! properties.
    //!
    //! The functions that start with "deconstruct" calculate internal properties from these
    //! external properties. Everything else in the product must be known. They throw
    //! std::runtime_error if the inputs are not given at the same wavelengths. Problems at single
    //! wavelengths (opaque material, results that are not physical) do not throw. They are
    //! reported in the diagnostics of the result.
    struct ExternalProperties
    {
        FenestrationCommon::CSeries Tf;
        FenestrationCommon::CSeries Tb;
        FenestrationCommon::CSeries Rf;
        FenestrationCommon::CSeries Rb;

        //! \brief The same product seen from its back side.
        [[nodiscard]] ExternalProperties flipped() const;

        ///////////////////////////////////////////////////////////////////////////
        /// General functions. They are the equations of the model. The unknown may be at any
        /// place of the product. The functions of the cases below call them.
        ///
        /// A known part is given as an Assembly. It can be one interface, several known
        /// components, or a part that is known only by its external properties. It is given as
        /// it is seen in the product: its front is towards the front of the product. The
        /// arguments are in the order in which the parts and the bulk layers lie in the product,
        /// from the front to the back.
        ///////////////////////////////////////////////////////////////////////////

        //! \brief External properties of the part behind a known front part.
        //!
        //! The known front part and the bulk layer behind it are removed from the product. The
        //! part that remains is returned as a whole. It may be one interface or several layers.
        [[nodiscard]] WithDiagnostics<ExternalProperties>
          deconstructPartBehind(const Assembly & frontPart,
                                const Bulk & bulk,
                                const Tolerances & tolerances = {}) const;

        //! \brief External properties of the part in front of a known back part.
        //!
        //! The bulk layer in front of the known back part and that part are removed from the
        //! product.
        [[nodiscard]] WithDiagnostics<ExternalProperties>
          deconstructPartInFrontOf(const Bulk & bulk,
                                   const Assembly & backPart,
                                   const Tolerances & tolerances = {}) const;

        //! \brief External properties of the part that has a known part on each side.
        //!
        //! frontBulk is the bulk layer between the front part and the part in the middle.
        //! backBulk is the bulk layer between the part in the middle and the back part. Both
        //! known parts are removed. The part in the middle is returned as a whole. It may be one
        //! interface or several layers.
        [[nodiscard]] WithDiagnostics<ExternalProperties>
          deconstructPartInTheMiddle(const Assembly & frontPart,
                                     const Bulk & frontBulk,
                                     const Bulk & backBulk,
                                     const Assembly & backPart,
                                     const Tolerances & tolerances = {}) const;

        //! \brief Internal transmittance of a bulk layer that has a known part on each side.
        //!
        //! Only the two transmittances of the product are used. Each of them gives one equation
        //! for the same unknown, and the mean of the two equations is solved. thickness is the
        //! thickness of the bulk layer in the product. It is stored in the result.
        [[nodiscard]] WithDiagnostics<Bulk>
          deconstructBulk(const Assembly & frontPart,
                          const Assembly & backPart,
                          double thickness,
                          const Tolerances & tolerances = {}) const;

        //! \brief Internal properties of a part that consists of two equal interfaces with a
        //! bulk layer between them.
        //!
        //! The interfaces do not absorb. An uncoated pane is such a part, and it is the first
        //! case of the sources. This is the only deconstruction that needs no known part. A
        //! calculation that starts from measurements alone starts with it. thickness is the
        //! thickness of the bulk layer, for a pane the thickness of the pane. It is stored in
        //! the result.
        [[nodiscard]] WithDiagnostics<Monolithic>
          deconstructMonolithic(double thickness,
                                ReflectanceChoice choice = ReflectanceChoice::Average,
                                const Tolerances & tolerances = {}) const;

        ///////////////////////////////////////////////////////////////////////////
        /// Functions of the cases of the sources (LaminateEquations, pylam, Optics 5.1). Each
        /// of them takes the products of one case, calls one general function and applies the
        /// rules of Optics 5.1 for that case.
        ///////////////////////////////////////////////////////////////////////////

        //! \brief Internal properties of the coating of a coated pane.
        //!
        //! Result is oriented in the same way as the coating in the pane. For coating on the back
        //! side, front.r is the reflectance seen from the substrate. Its coated side is coatedSide.
        [[nodiscard]] WithDiagnostics<Interface>
          deconstructCoating(const Monolithic & substrate,
                             FenestrationCommon::Side coatedSide,
                             const Tolerances & tolerances = {}) const;

        //! \brief Internal transmittance of the interlayer of a laminate of two uncoated panes.
        //!
        //! It is assumed that there is no reflection between the interlayer and the panes.
        //! thickness is the thickness of the interlayer in the laminate. It is stored in the
        //! result.
        [[nodiscard]] WithDiagnostics<Bulk>
          deconstructInterlayer(const Monolithic & front,
                                const Monolithic & back,
                                double thickness,
                                const Tolerances & tolerances = {}) const;

        //! \brief Internal properties of a coating that is placed between a pane and the
        //! interlayer of a laminate.
        //!
        //! coatedPane is the pane that carries the coating. For Front the coating lies between
        //! the front pane and the interlayer, on the back side of the front pane, and its coated
        //! side is Back. For Back the coating lies between the interlayer and the back pane, on
        //! the front side of the back pane, and its coated side is Front.
        //!
        //! The result is oriented in the same way as the coating in the laminate: front.r is
        //! the reflectance seen from the front of the laminate, back.r the reflectance seen from
        //! its back.
        [[nodiscard]] WithDiagnostics<Interface> deconstructEmbeddedCoating(
          const Monolithic & front,
          const Monolithic & back,
          const Bulk & interlayer,
          FenestrationCommon::Side coatedPane = FenestrationCommon::Side::Front,
          const Tolerances & tolerances = {}) const;

        //! \brief Internal properties of the interface between two thick layers that are in
        //! direct contact (ISO 9050, B.5.2).
        //!
        //! frontSurface is the interface between air and the front layer, backSurface the
        //! interface between the back layer and air. Both may absorb and may have different
        //! reflectances on their two sides.
        [[nodiscard]] WithDiagnostics<Interface>
          deconstructDoubleMonolithic(const Interface & frontSurface,
                                      const Bulk & frontBulk,
                                      const Interface & backSurface,
                                      const Bulk & backBulk,
                                      const Tolerances & tolerances = {}) const;

        //! \brief The same for two layers that have uncoated surfaces to the air.
        [[nodiscard]] WithDiagnostics<Interface>
          deconstructDoubleMonolithic(const Monolithic & front,
                                      const Monolithic & back,
                                      const Tolerances & tolerances = {}) const;
    };

    //! \brief Internal properties of an uncoated pane. Result of deconstructMonolithic.
    //!
    //! Both surfaces of the pane are bare surfaces towards the air. They are identical and do
    //! not absorb, so that the surface transmittance is one minus the surface reflectance. A
    //! pane with a coating is not a Monolithic.
    struct Monolithic
    {
        FenestrationCommon::CSeries surfaceReflectance;
        //! The glass of the pane.
        Bulk bulk;
    };
}   // namespace CompoundProduct
