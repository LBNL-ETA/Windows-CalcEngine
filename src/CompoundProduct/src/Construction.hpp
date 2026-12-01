#pragma once

#include <vector>

#include "CompoundProductTypes.hpp"

namespace CompoundProduct
{
    //! \brief A product that is assembled from parts, from the front to the back.
    //!
    //! An assembly starts with one part. Every step adds one bulk layer and the part behind it,
    //! so that parts and bulk layers always alternate:
    //!
    //!     Assembly(frontPart).append(bulk, part).append(bulk, part).externalProperties()
    //!
    //! A part is given in one of three ways: as one Interface, as another Assembly, or as
    //! ExternalProperties of a part that is known only as a whole (a measured product, or the
    //! result of deconstructPartBehind, deconstructPartInFrontOf and deconstructPartInTheMiddle).
    //!
    //! An interface lies between the two media between which it was determined. append
    //! compares the medium of the bulk layer with the media of the two interfaces that touch
    //! it. An interface is turned if its other side has the medium of the bulk layer, so that a
    //! coating can be given from either side:
    //!
    //!     laminate = frontPane.append(interlayer, coating).append(glass, surface)
    //!
    //! append throws std::runtime_error if neither side of the interface has the medium of the
    //! bulk layer. An assembly of several components is never turned, only checked. A side or a
    //! bulk layer without a medium is not checked. A part that is known only as a whole has no
    //! media. An interface with the same medium on both sides is stored as it is given.
    //!
    //! An assembly is the only way to write a product. A product in which two interfaces touch,
    //! or which ends with a bulk layer, cannot be written.
    //!
    //! The components of an assembly can be read with front and segments. A part that is known
    //! only as a whole is one interface in them, because nothing inside it is known.
    //!
    //! append and flipped do not change the assembly. They return a new one.
    class Assembly
    {
    public:
        //! \brief A bulk layer together with the interface that closes it at the back.
        struct Segment
        {
            Bulk bulk;
            Interface backInterface;
        };

        explicit Assembly(const Interface & frontPart);
        explicit Assembly(const ExternalProperties & frontPart);

        [[nodiscard]] Assembly append(const Bulk & bulk, const Interface & part) const;
        [[nodiscard]] Assembly append(const Bulk & bulk, const ExternalProperties & part) const;
        [[nodiscard]] Assembly append(const Bulk & bulk, const Assembly & part) const;

        //! Adds one bulk layer that is followed by an interface without reflection (t = 1,
        //! r = 0). This is the interface between glass and an interlayer, and between two
        //! layers in contact:
        //!
        //!     laminate = surface.append(glass).append(interlayer).append(glass, surface)
        //!
        //! The interface has the medium of the bulk layer on its front side. Its back side has
        //! no medium, so that any bulk layer can follow.
        [[nodiscard]] Assembly append(const Bulk & bulk) const;

        //! The same assembly seen from its back side.
        [[nodiscard]] Assembly flipped() const;

        //! The first interface of the assembly.
        [[nodiscard]] const Interface & front() const;

        //! Everything behind the first interface, from the front to the back. An assembly of one
        //! interface has no segment.
        [[nodiscard]] const std::vector<Segment> & segments() const;

        //! Throws std::runtime_error if the parts are not given at the same wavelengths.
        [[nodiscard]] ExternalProperties externalProperties() const;

    private:
        // The deconstruction places a known part next to a bulk layer in the same way as append.
        friend struct ExternalProperties;

        //! The same assembly with its front towards the given medium. An assembly of one
        //! interface is turned if its other side has that medium. Throws std::runtime_error if
        //! the media do not match.
        [[nodiscard]] Assembly withFrontTowards(const std::optional<Medium> & medium) const;

        //! The same for the back of the assembly.
        [[nodiscard]] Assembly withBackTowards(const std::optional<Medium> & medium) const;

        Interface m_Front;
        std::vector<Segment> m_Segments;
    };

    //! \brief Interface that does not reflect (for example glass to interlayer).
    //!
    //! frontMedium and backMedium are the media in front of the interface and behind it.
    [[nodiscard]] Interface
      nonReflectingInterface(const std::vector<double> & wavelengths,
                             const std::optional<Medium> & frontMedium = std::nullopt,
                             const std::optional<Medium> & backMedium = std::nullopt);

    //! \brief Sorted wavelengths that are present in at least one of the products.
    [[nodiscard]] std::vector<double>
      commonWavelengths(const std::vector<ExternalProperties> & products);
}   // namespace CompoundProduct
