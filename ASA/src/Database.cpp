#include "Database.h"

#include <stdexcept>
#include <cstdio>
#include <exception>
#include <utility>

void Database::Start(const DbSettings& settings)
{
    std::lock_guard<std::mutex> lock(work_mutex_);
    if (worker_.joinable())
        throw std::logic_error("CreatureColors database worker is already running");

    auto backend = settings.use_mysql ? MakeMysqlBackend(settings) : MakeSqliteBackend(settings);
    table_ready_ = false;
    table_done_ = nullptr;
    worker_ = std::jthread(&Database::WorkerLoop, this);
    backend_ = std::move(backend);
    stopping_ = false;
}

// Runs the work already queued (template saves, overwrites, deletes) before the worker exits, so a command
// sent just before an unload or hot reload still lands. Nothing new is accepted once stopping. Completions
// are not delivered after Stop: the write is kept, the chat reply is dropped.
void Database::Stop()
{
    {
        std::lock_guard<std::mutex> lock(work_mutex_);
        stopping_ = true;
    }
    work_cv_.notify_all();
    if (worker_.joinable())
        worker_.join();

    backend_.reset();

    std::lock_guard<std::mutex> lock(done_mutex_);
    done_.clear();
}

void Database::Pump()
{
    std::deque<Continuation> ready;
    {
        std::lock_guard<std::mutex> lock(done_mutex_);
        if (done_.empty())
            return;
        ready.swap(done_);
    }
    for (auto& fn : ready)
    {
        if (fn)
            fn();
    }
}

bool Database::Idle()
{
    std::lock_guard<std::mutex> lock(work_mutex_);
    return work_.empty() && !running_;
}

void Database::Enqueue(Work work)
{
    {
        std::lock_guard<std::mutex> lock(work_mutex_);
        if (stopping_)
            return;
        work_.push_back(std::move(work));
    }
    work_cv_.notify_one();
}

// The table was not there or could not be checked at the start: tries again. False when the storage still can't be
// reached, so the caller does not have to wait for a second timeout.
bool Database::RetryTable(std::string& error)
{
    const TableResult result = backend_->EnsureTable(error);
    if (result == TableResult::Ready)
    {
        table_ready_ = true;
        if (table_done_)
        {
            std::lock_guard<std::mutex> lock(done_mutex_);
            done_.push_back([done = table_done_] { done(true, std::string()); });
        }
    }
    return result != TableResult::Unreachable;
}

void Database::WorkerLoop()
{
    for (;;)
    {
        Work job;
        {
            std::unique_lock<std::mutex> lock(work_mutex_);
            running_ = false;
            work_cv_.wait(lock, [this] { return stopping_ || !work_.empty(); });
            if (work_.empty())
                break; // stop requested and the queue is drained
            job = std::move(work_.front());
            work_.pop_front();
            running_ = true;
        }

        try
        {
            Continuation cont;
            try
            {
                std::string error;
                if (job.needs_table && !table_ready_ && !RetryTable(error))
                    cont = [failed = std::move(job.failed), error] { failed(error); };
                else
                    cont = job.run();
            }
            catch (const std::exception& error)
            {
                cont = [failed = std::move(job.failed), message = std::string(error.what())]() mutable
                {
                    failed(std::move(message));
                };
            }
            catch (...)
            {
                cont = [failed = std::move(job.failed)] { failed("Database operation failed"); };
            }

            if (cont)
            {
                std::lock_guard<std::mutex> lock(done_mutex_);
                done_.push_back(std::move(cont));
            }
        }
        catch (...)
        {
            std::fputs("CreatureColors could not queue a database completion\n", stderr);
        }
    }
}

void Database::EnsureTable(std::function<void(bool, std::string)> done)
{
    Enqueue({[this, done]() -> Continuation {
        table_done_ = done;
        std::string error;
        const bool ok = backend_->EnsureTable(error) == TableResult::Ready;
        table_ready_ = ok;
        return [done, ok, error] { done(ok, error); };
    }, [done](std::string error) { done(false, std::move(error)); }, false});
}

void Database::InsertIfAbsent(const std::string& eos_id, const std::string& name, const ColorTemplate& tpl,
                              std::function<void(InsertResult, std::string)> done)
{
    Enqueue({[this, eos_id, name, tpl, done]() -> Continuation {
        std::string error;
        const InsertResult result = backend_->InsertIfAbsent(eos_id, name, tpl, error);
        return [done, result, error] { done(result, error); };
    }, [done](std::string error) { done(InsertResult::Error, std::move(error)); }});
}

void Database::Upsert(const std::string& eos_id, const std::string& name, const ColorTemplate& tpl,
                      std::function<void(bool, std::string)> done)
{
    Enqueue({[this, eos_id, name, tpl, done]() -> Continuation {
        std::string error;
        const bool ok = backend_->Upsert(eos_id, name, tpl, error);
        return [done, ok, error] { done(ok, error); };
    }, [done](std::string error) { done(false, std::move(error)); }});
}

void Database::Fetch(const std::string& eos_id, const std::string& name,
                     std::function<void(bool, std::optional<ColorTemplate>, std::string)> done)
{
    Enqueue({[this, eos_id, name, done]() mutable -> Continuation {
        std::string error;
        std::optional<ColorTemplate> tpl;
        const bool ok = backend_->Fetch(eos_id, name, tpl, error);
        return [done = std::move(done), ok, tpl = std::move(tpl), error = std::move(error)]() mutable {
            done(ok, std::move(tpl), std::move(error));
        };
    }, [done](std::string error) { done(false, std::nullopt, std::move(error)); }});
}

void Database::List(const std::string& eos_id,
                    std::function<void(bool, std::vector<TemplateEntry>, std::string)> done)
{
    Enqueue({[this, eos_id, done]() mutable -> Continuation {
        std::string error;
        std::vector<TemplateEntry> entries;
        const bool ok = backend_->List(eos_id, entries, error);
        return [done = std::move(done), ok, entries = std::move(entries), error = std::move(error)]() mutable {
            done(ok, std::move(entries), std::move(error));
        };
    }, [done](std::string error) { done(false, {}, std::move(error)); }});
}

void Database::Delete(const std::string& eos_id, const std::string& name,
                      std::function<void(bool, bool, std::string)> done)
{
    Enqueue({[this, eos_id, name, done]() -> Continuation {
        std::string error;
        bool deleted = false;
        const bool ok = backend_->Delete(eos_id, name, deleted, error);
        return [done, ok, deleted, error] { done(ok, deleted, error); };
    }, [done](std::string error) { done(false, false, std::move(error)); }});
}
