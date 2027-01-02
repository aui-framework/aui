// SPDX-License-Identifier: MPL-2.0
#pragma once

namespace ass {
/**
 * @brief Determines how an image fits its destination.
 * @ingroup ass_properties
 */
enum class Sizing {
    /**
     * @brief Image is kept at its original size.
     */
    NONE,

    /**
     * @brief Resize image to view's area without keeping aspect ratio.
     */
    FIT,

    /**
     * @brief Center the image.
     */
    CENTER,

    /**
     * @brief Tile texture. Use with Repeat::X_y.
     */
    TILE,

    /**
     * @brief Resize image to view's content area without keeping aspect ratio.
     */
    FIT_PADDING,

    /**
     * @brief Resize image to view's area keeping aspect ratio and cutting of excess parts. Matches CSS
     * background-size: cover
     */
    COVER,

    /**
     * @brief Resize image to view's area keeping aspect ratio and keeping space not covered by the image. Matches
     * CSS background-size: contain
     */
    CONTAIN,

    /**
     * @brief Resize image to view's content area keeping aspect ratio and keeping space not covered by the image.
     * Partially matches CSS background-size: contain
     */
    CONTAIN_PADDING,

    /**
     * @brief Texture divided by 4 parts of the same size, keeping their original size. Useful for textured buttons
     * and inputs in games.
     * @details When the view is larger than the texture, the free space is covered by stretching the central row
     * (for vertical) and the central column (for horizontal).
     */
    SPLIT_2X2,

    /**
     * @brief Texture is cropped by BackgroundCropping rule.
     */
    CROPPED,
};
}   // namespace ass
