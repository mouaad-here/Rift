#pragma once
#include <uiautomationclient.h>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <deque>
#include <atomic>
#include <wrl/client.h>
#include <vector>
#include <string>
#include <utility>

// UI Automation providers can block on another process. Keep all provider
// objects on one MTA thread and pass only window IDs and tab labels to Rift.
class BrowserTabs {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
public:
    struct Tab { HWND hwnd; std::wstring name; size_t id; };
private:
    struct Work {unsigned generation; std::vector<HWND> windows; size_t pick;};
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Work> jobs;
    std::vector<Tab> completed;
    std::atomic<unsigned> generation{0};
    std::atomic<bool> quitting{false};
    std::thread worker;

    void run() {
        if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))return;
        {
            Ptr<IUIAutomation> ui;
            constexpr CLSID cls={0xff48dba4,0x60ef,0x4201,{0xaa,0x87,0x54,0x10,0x3e,0xef,0x59,0x4e}};
            if(SUCCEEDED(CoCreateInstance(cls,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&ui))))loop(ui.Get());
        }
        CoUninitialize();
    }
    void loop(IUIAutomation* ui) {
        Ptr<IUIAutomationCondition> all;
        if(FAILED(ui->CreateTrueCondition(&all)))return;
        struct Pick {Ptr<IUIAutomationSelectionItemPattern> select; Ptr<IUIAutomationElement> element;};
        std::vector<Pick> picks;
        unsigned scanned=0;
        while(!quitting) {
            std::unique_lock lock(mutex);
            wake.wait(lock,[&]{return quitting || !jobs.empty();});
            if(quitting)return;
            Work job=std::move(jobs.front());jobs.pop_front();
            lock.unlock();
            if(job.pick) {
                if(scanned==job.generation && job.pick<=picks.size()) {
                    auto& p=picks[job.pick-1];
                    p.select->Select();
                    BOOL selected=FALSE;
                    if(SUCCEEDED(p.select->get_CurrentIsSelected(&selected)) && !selected) {
                        Ptr<IUIAutomationInvokePattern> invoke;
                        if(SUCCEEDED(p.element->GetCurrentPatternAs(UIA_InvokePatternId,IID_PPV_ARGS(&invoke))) && invoke)
                            invoke->Invoke();
                    }
                }
                continue;
            }
            if(job.generation!=generation)continue;
            picks.clear();
            scanned=job.generation;
            for(HWND h:job.windows) {
                if(quitting || generation!=scanned)break;
                Ptr<IUIAutomationElement> root;
                if(FAILED(ui->ElementFromHandle(h,&root)) || !root)continue;
                // Walk the browser chrome only. Never descend into web documents.
                std::deque<std::pair<Ptr<IUIAutomationElement>,int>> pending;
                pending.emplace_back(root,0);
                std::vector<Tab> found;
                int budget=1500;
                while(!pending.empty() && !quitting && generation==scanned && budget>0) {
                    auto [node,depth]=std::move(pending.front());pending.pop_front();
                    Ptr<IUIAutomationElementArray> children;
                    if(FAILED(node->FindAll(TreeScope_Children,all.Get(),&children)) || !children)continue;
                    int n=0; children->get_Length(&n);
                    for(int i=0;i<n && budget-->0 && generation==scanned;i++) {
                        Ptr<IUIAutomationElement> child;
                        CONTROLTYPEID type=0;
                        if(FAILED(children->GetElement(i,&child)) || !child ||
                           FAILED(child->get_CurrentControlType(&type)))continue;
                        if(type==UIA_TabItemControlTypeId) {
                            Ptr<IUIAutomationSelectionItemPattern> select;
                            BOOL current=TRUE;
                            if(FAILED(child->GetCurrentPatternAs(UIA_SelectionItemPatternId,IID_PPV_ARGS(&select))) ||
                               !select || FAILED(select->get_CurrentIsSelected(&current)) || current)continue;
                            BSTR text=nullptr;
                            child->get_CurrentName(&text);
                            if(text && *text) {
                                picks.push_back({select,child});
                                found.push_back({h,text,picks.size()});
                            }
                            SysFreeString(text);
                        }else if(depth<18 && type!=UIA_DocumentControlTypeId && type!=UIA_EditControlTypeId &&
                                 type!=UIA_ButtonControlTypeId && type!=UIA_TextControlTypeId &&
                                 type!=UIA_MenuItemControlTypeId && type!=UIA_ImageControlTypeId)
                            pending.emplace_back(std::move(child),depth+1);
                    }
                }
                std::lock_guard guard(mutex);
                if(scanned==generation)for(auto& entry:found)completed.push_back(std::move(entry));
            }
        }
    }
public:
    ~BrowserTabs() {
        { std::lock_guard guard(mutex);quitting=true;++generation; }
        wake.notify_one();
        if(worker.joinable())worker.join();
    }
    void scan(std::vector<HWND> windows) {
        if(!worker.joinable() && windows.empty())return;
        if(!worker.joinable())worker=std::thread([this]{run();});
        std::lock_guard guard(mutex);
        completed.clear();
        jobs.push_back({++generation,std::move(windows),0});
        wake.notify_one();
    }
    std::vector<Tab> take() {
        std::lock_guard guard(mutex);
        return std::exchange(completed,{});
    }
    void select(size_t id) {
        std::lock_guard guard(mutex);
        jobs.push_back({generation.load(),{},id});
        wake.notify_one();
    }
};
