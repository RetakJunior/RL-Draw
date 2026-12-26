// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <kis_types.h>
#include <memory>
class KisTransaction;
class KisSurrogateUndoStore;

class RLHistoryManager
{
public:
    explicit RLHistoryManager(KisSurrogateUndoStore *store);
    ~RLHistoryManager();
    void begin(KisPaintDeviceSP device);
    void finish(KisImageSP image, bool commit);
    bool active() const;
    bool canUndo() const;
    bool canRedo() const;
    void step(KisImageSP image, bool forward);

private:
    KisSurrogateUndoStore *const store; // owned by KisImage
    std::unique_ptr<KisTransaction> pending;
};
