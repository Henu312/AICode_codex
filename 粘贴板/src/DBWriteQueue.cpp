#include "DBWriteQueue.h"

void DBWriteQueue::Start(StorageModule* storage) {
    Stop();
    storage_ = storage;
    running_ = true;
    workerThread_ = std::thread(&DBWriteQueue::WorkerLoop, this);
}

void DBWriteQueue::Stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!running_) {
            return;
        }
        running_ = false;
    }
    cv_.notify_all();
    if (workerThread_.joinable()) {
        workerThread_.join();
    }
}

void DBWriteQueue::Enqueue(const ClipItem& item) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!running_) {
            return;
        }
        queue_.push(item);
    }
    cv_.notify_one();
}

void DBWriteQueue::WorkerLoop() {
    while (true) {
        ClipItem item;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this]() { return !running_ || !queue_.empty(); });
            if (!running_ && queue_.empty()) {
                break;
            }
            item = queue_.front();
            queue_.pop();
        }
        if (storage_ != nullptr) {
            storage_->InsertItem(item);
        }
    }
}
