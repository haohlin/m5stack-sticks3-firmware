// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// U184 owns favourite state. The compact Stick UI keeps all favourites and
// only non-favourites U184 heard during its one-hour active window.
inline bool shouldDisplayU184Node(bool isMine, bool isFavorite, bool isActive)
{
    return !isMine && (isFavorite || isActive);
}

inline bool u184FavoriteFlag(bool isMine, bool isFavorite)
{
    return !isMine && isFavorite;
}
