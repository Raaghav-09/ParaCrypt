#include "JobQueue.hpp"

#include "ThreadPool.hpp"

#include <algorithm>
#include <map>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace vault::jobs {

void JobQueue::enqueue(const VaultJob& job) {
    jobs_.push(job);
}

void JobQueue::enqueueManifest(Action action, const manifest::VaultManifest& manifest) {
    for (const manifest::FileManifest& file : manifest.files()) {
        for (const manifest::ChunkManifest& chunk : file.chunks) {
            enqueue(VaultJob{action, file, chunk});
        }
    }
}

bool JobQueue::executeAll(
    const crypto::EncryptionEngine& encryptionEngine,
    const crypto::CryptoKey& key,
    storage::StorageAdapter& storageAdapter,
    metadata::MetadataStore& metadataStore,
    const manifest::VaultManifest& manifest,
    std::string& error
) {
    if (!metadataStore.saveManifest(manifest, error)) {
        return false;
    }

    if (!storageAdapter.prepareWrite(manifest, error)) {
        return false;
    }

    // Chunks belonging to the same file must run in order on one worker,
    // since writeChunk() appends to that file's temp output sequentially.
    // Different files have no such dependency, so they run in parallel.
    std::vector<std::vector<VaultJob>> jobsByFile;
    std::map<std::string, std::size_t> fileGroupIndex;
    while (!jobs_.empty()) {
        VaultJob job = std::move(jobs_.front());
        jobs_.pop();

        auto [it, inserted] = fileGroupIndex.try_emplace(job.file.fileId, jobsByFile.size());
        if (inserted) {
            jobsByFile.emplace_back();
        }
        jobsByFile[it->second].push_back(std::move(job));
    }

    const std::size_t workerCount = std::max<std::size_t>(
        1,
        std::min<std::size_t>(jobsByFile.size(), std::thread::hardware_concurrency())
    );

    std::mutex resultMutex;
    bool anyFailure = false;
    std::string firstError;

    {
        ThreadPool pool(workerCount);
        for (auto& fileJobs : jobsByFile) {
            pool.submit([this, &fileJobs, &encryptionEngine, &key, &storageAdapter, &resultMutex, &anyFailure, &firstError]() {
                for (const VaultJob& job : fileJobs) {
                    {
                        std::lock_guard<std::mutex> lock(resultMutex);
                        if (anyFailure) {
                            return;
                        }
                    }

                    std::string jobError;
                    if (!executeJob(job, encryptionEngine, key, storageAdapter, jobError)) {
                        std::lock_guard<std::mutex> lock(resultMutex);
                        if (!anyFailure) {
                            anyFailure = true;
                            firstError = jobError;
                        }
                        return;
                    }
                }
            });
        }

        pool.waitAll();
    }

    if (anyFailure) {
        error = firstError;
        storageAdapter.discardWrite(manifest);
        return false;
    }

    if (!storageAdapter.commitWrite(manifest, error)) {
        storageAdapter.discardWrite(manifest);
        return false;
    }

    return true;
}

bool JobQueue::empty() const {
    return jobs_.empty();
}

std::size_t JobQueue::size() const {
    return jobs_.size();
}

bool JobQueue::executeJob(
    const VaultJob& job,
    const crypto::EncryptionEngine& encryptionEngine,
    const crypto::CryptoKey& key,
    storage::StorageAdapter& storageAdapter,
    std::string& error
) const {
    crypto::ByteBuffer input;
    if (!storageAdapter.readChunk(job.file, job.chunk, input, error)) {
        return false;
    }

    crypto::EncryptionContext context;
    context.fileId = job.file.fileId;
    context.chunkIndex = job.chunk.index;
    context.offset = job.chunk.offset;
    context.plainSize = job.chunk.plainSize;
    context.storageKey = job.chunk.storageKey;

    crypto::ByteBuffer output;
    const bool transformed = job.action == Action::Encrypt
        ? encryptionEngine.encrypt(input, key, context, output, error)
        : encryptionEngine.decrypt(input, key, context, output, error);

    if (!transformed) {
        return false;
    }

    return storageAdapter.writeChunk(job.file, job.chunk, output, error);
}

} // namespace vault::jobs
