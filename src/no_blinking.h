#pragma once
#ifndef CATA_SRC_NO_BLINKING_H
#define CATA_SRC_NO_BLINKING_H

/**
 * Set by the --no-blinking command-line flag (defined in color.cpp). Disables the blink text
 * attribute and the overmap's blinking overlays, for players sensitive to flashing and for
 * scripts that compare screen captures. Adapted from Cataclysm: Bright Nights PR #8222.
 */
extern bool no_blinking;

#endif // CATA_SRC_NO_BLINKING_H
