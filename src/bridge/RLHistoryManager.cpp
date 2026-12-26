// SPDX-License-Identifier: GPL-3.0-only
#include "RLHistoryManager.h"
#include <KisImageBarrierLock.h>
#include <kis_image.h>
#include <kis_transaction.h>
#include <kis_undo_stores.h>

RLHistoryManager::RLHistoryManager(KisSurrogateUndoStore *s)
    : store(s)
{
}
RLHistoryManager::~RLHistoryManager() = default;
void RLHistoryManager::begin(KisPaintDeviceSP device)
{
    pending = std::make_unique<KisTransaction>(device);
}
void RLHistoryManager::finish(KisImageSP image, bool commit)
{
    if (commit) {
        pending->commit(image->undoAdapter());
    } else {
        KisImageBarrierLock lock(image);
        pending->revert();
    }
    pending.reset();
}
bool RLHistoryManager::active() const
{
    return bool(pending);
}
bool RLHistoryManager::canUndo() const
{
    return store->canUndo();
}
bool RLHistoryManager::canRedo() const
{
    return store->canRedo();
}
void RLHistoryManager::step(KisImageSP image, bool forward)
{
    KisImageBarrierLock lock(image);
    if (forward)
        store->redo();
    else
        store->undo();
}
