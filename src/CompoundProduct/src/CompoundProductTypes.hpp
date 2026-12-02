#pragma once

#include <optional>
#include <string>
#include <vector>

#include <WCECommon.hpp>

namespace CompoundProduct
{
    enum class Warning
    {
        //! General functions: a bulk layer next to the unknown part is opaque.
        OpaqueLayer,
        //! Uncoated pane: the pane is opaque.
        OpaquePane,
        //! Coating on a pane: the glass under the coating is opaque.
        OpaqueSubstrate,
        //! Interlayer: the laminate is opaque.
        OpaqueLaminate,
        //! Coating inside a laminate: a pane or the interlayer of the laminate is opaque.
        OpaqueLaminateLayer,
        //! Two thick layers in contact: one of the two layers is opaque.
        OpaqueThickLayer,
        NoData,
        //! Uncoated pane, two thick layers in contact and the general functions.
        UnphysicalClamped,
        UnphysicalCoatingClamped,
        UnphysicalEmbeddedCoatingClamped,
        UnphysicalInterlayerClamped,
        //! Coating on a pane: the calculated value is kept.
        InsensitiveCoatingSubstrateSide,
        //! Coating inside a laminate: the reflectance on the glass side is set to zero.
        InsensitiveEmbeddedCoatingSubstrateSide,
        //! Coating inside a laminate: transmittance and reflectance on the interlayer side are
        //! set to zero.
        InsensitiveCoatingInterlayerSide,
        InsensitiveInterlayer,
        InsensitiveThicknessReduction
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

    //! \brief Kind of material on one side of an interface.
    //!
    //! The properties of an interface depend on the two media that it separates. A coating
    //! between glass and air and the same coating between glass and PVB are two different
    //! interfaces.
    enum class Medium
    {
        Air,
        Glass,
        PVB
    };

    //! \brief Bulk material between two interfaces.
    //!
    //! tau is the internal transmittance for one pass through the layer. thickness is the
    //! thickness of the layer for which tau holds. Its unit is free, but a new thickness must
    //! be given in the same unit. The equations of construction and deconstruction use tau
    //! only.
    //!
    //! medium is the kind of material of the layer. An interface next to the layer must have
    //! the same medium on the side that touches it. A layer without a medium is not checked.
    struct Bulk
    {
        FenestrationCommon::CSeries tau;
        double thickness;
        std::optional<Medium> medium{};

        //! \brief The same material at another thickness.
        //!
        //! Throws std::runtime_error if the thickness of this layer is not positive or if
        //! newThickness is negative. This layer is not changed.
        //! The same material at another thickness. Where the thickness is reduced and the
        //! internal transmittance is above zero and below the sensitivity threshold, the result
        //! may be inaccurate and the warning InsensitiveThicknessReduction is given (Optics 5.1).
        [[nodiscard]] WithDiagnostics<Bulk> atThickness(double newThickness,
                                                        const Tolerances & tolerances = {}) const;
    };

    //! \brief One side of an interface.
    //!
    //! t is the transmittance and r the reflectance of the interface for light that arrives at
    //! this side. medium is the medium that touches this side, the one from which that light
    //! arrives. A side without a medium is not checked.
    struct InterfaceSide
    {
        FenestrationCommon::CSeries t;
        FenestrationCommon::CSeries r;
        std::optional<Medium> medium{};
    };

    //! \brief Internal properties of one interface.
    //!
    //! front holds the transmittance and the reflectance for light that travels from the front
    //! of the product to the back. back holds the same for light that travels in the opposite
    //! direction. Small letters are used for internal properties.
    //!
    //! Each side holds the medium that touches it. An interface can be used only between the
    //! two media between which it was determined. An assembly turns an interface so that its
    //! media match the bulk layers next to it (see Assembly).
    struct Interface
    {
        InterfaceSide front;
        InterfaceSide back;

        //! \brief The same interface seen from its other side. The two sides are exchanged.
        [[nodiscard]] Interface flipped() const;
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
        //! thickness of the bulk layer in the product and medium is its medium. Both are stored
        //! in the result.
        [[nodiscard]] WithDiagnostics<Bulk>
          deconstructBulk(const Assembly & frontPart,
                          const Assembly & backPart,
                          double thickness,
                          Medium medium,
                          const Tolerances & tolerances = {}) const;

        //! \brief Internal properties of a part that consists of two equal interfaces with a
        //! bulk layer between them.
        //!
        //! The interfaces do not absorb. An uncoated pane is such a part, and it is the first
        //! case of the sources. This is the only deconstruction that needs no known part. A
        //! calculation that starts from measurements alone starts with it. thickness is the
        //! thickness of the bulk layer, for a pane the thickness of the pane. It is stored in
        //! the result. The medium of the bulk layer in the result is Glass.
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
        //! side, front.r is the reflectance seen from the substrate. Its two media are the
        //! medium of the substrate and Air.
        [[nodiscard]] WithDiagnostics<Interface>
          deconstructCoating(const Monolithic & substrate,
                             FenestrationCommon::Side coatedSide,
                             const Tolerances & tolerances = {}) const;

        //! \brief Internal transmittance of the interlayer of a laminate of two uncoated panes.
        //!
        //! It is assumed that there is no reflection between the interlayer and the panes.
        //! thickness is the thickness of the interlayer in the laminate. It is stored in the
        //! result. The medium of the result is PVB.
        [[nodiscard]] WithDiagnostics<Bulk>
          deconstructInterlayer(const Monolithic & front,
                                const Monolithic & back,
                                double thickness,
                                const Tolerances & tolerances = {}) const;

        //! \brief Internal properties of a coating that is placed between a pane and the
        //! interlayer of a laminate.
        //!
        //! coatedPane is the pane that carries the coating. For Front the coating lies between
        //! the front pane and the interlayer. For Back the coating lies between the interlayer
        //! and the back pane. The two media of the result are the medium of that pane and the
        //! medium of the interlayer.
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
        //! reflectances on their two sides. The two media of the result are the media of the two
        //! layers.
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
