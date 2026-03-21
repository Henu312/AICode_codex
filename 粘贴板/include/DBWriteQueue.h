#pragma once

#include "Models.h"
#include "StorageModule.h"

#include <condition_variable>
#include <mutex>
#include <queue>
#include <thread>

class DBWriteQueue {
public:
    void Start(StorageModule* storage);
    void Stop();
    void Enqueue(const ClipItem& item);

private:
    std::queue<ClipItem> queue_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::thread workerThread_;
    bool running_ = false;
    StorageModule* storage_ = nullptr;

    void WorkerLoop();
};
