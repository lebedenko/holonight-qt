// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as C
import Holonight.Core
import Holonight.Controls

Window {
    id: root
    width: 640
    height: 320

    property string initialPath
    readonly property bool updated: initialPath.length > 0 && cells.itemAt(0).currentPath !== initialPath
    readonly property bool matches: {
        for (let i = 0; i < cells.count; ++i) {
            if (!cells.itemAt(i).equal)
                return false
        }
        return cells.count === 16
    }

    function reload(): void {
        initialPath = cells.itemAt(0).currentPath
        HnAppearance.reload()
    }

    Repeater {
        id: cells
        model: 16

        Item {
            id: cell
            required property int index
            x: index % 4 * 80
            y: Math.floor(index / 4) * 80
            width: 80
            height: 80
            readonly property string currentPath: installed.pathData
            readonly property bool equal: sameGeometry(local) && sameGeometry(provider)
                && sameGeometry(resolution) && local.pathData === currentPath
                && provider.pathData === currentPath

            function sameGeometry(item): bool {
                return item.shapeKind === installed.shapeKind
                    && item.effectiveRadius === installed.effectiveRadius
                    && item.effectiveChamfer === installed.effectiveChamfer
                    && item.chamferedCorners === installed.chamferedCorners
            }

            HnSurfaceFrame {
                id: installed
                width: cell.index === 14 ? 1 : 72.25
                height: cell.index === 15 ? 3.5 : 32.5
                cornerStyleOverride: [HnCornerStyle.Rounded, HnCornerStyle.Chamfered,
                                      HnCornerStyle.Hybrid, HnCornerStyle.Inherit][cell.index % 4]
                chamferedCornersOverride: cell.index
                borderWidth: [1, 0, 1.5, 2][cell.index % 4]
            }

            Resolution {
                id: resolution
                width: installed.width
                height: installed.height
                borderWidth: installed.borderWidth
                cornerStyleOverride: installed.cornerStyleOverride
                chamferedCornersOverride: installed.chamferedCornersOverride
            }

            Geometry {
                id: provider
                width: installed.width
                height: installed.height
                borderWidth: installed.borderWidth
                cornerStyleOverride: installed.cornerStyleOverride
                chamferedCornersOverride: installed.chamferedCornersOverride
            }

            LocalShape {
                id: local
                x: 320
                width: installed.width
                height: installed.height
                borderWidth: installed.borderWidth
                cornerStyleOverride: installed.cornerStyleOverride
                chamferedCornersOverride: installed.chamferedCornersOverride
            }

            HnSurfaceFrame {
                y: 40
                width: installed.width
                height: installed.height
                borderWidth: installed.borderWidth
                cornerStyleOverride: installed.cornerStyleOverride
                chamferedCornersOverride: installed.chamferedCornersOverride
            }

            SharedShape {
                x: 320
                y: 40
                width: installed.width
                height: installed.height
                borderWidth: installed.borderWidth
                pathData: provider.pathData
            }
        }
    }
}
