// SPDX-License-Identifier: GPL-3.0-only
#include <QQuickWindow>
#import <UIKit/UIKit.h>
QMarginsF safeInsets(QQuickWindow *window)
{
    UIView *view = (__bridge UIView *)reinterpret_cast<void *>(window->winId());
    const UIEdgeInsets insets = view.safeAreaInsets;
    return { insets.left, insets.top, insets.right, insets.bottom };
}
