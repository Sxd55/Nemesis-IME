// Production TIP scheduler with synthetic memory only; no installed IPC/editor.
#define wmain PreviousCommitTestMain
#include "native-commit-transactions.cpp"
#undef wmain
#include <thread>
static int backgroundCases=0;
static void WaitDone(Fixture& f) {
    const auto deadline=GetTickCount64()+10000;
    while(f.tip->_memoryIo&&f.tip->_memoryIo->job.valid()&&GetTickCount64()<deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        f.tip->_FlushLearning(false);
    }
    assert(!f.tip->_memoryIo||!f.tip->_memoryIo->job.valid());
}
static long long DiskCount(const std::string& path,size_t fields,const std::vector<std::string>& key) {
    py::memory::Store disk(fields);assert(disk.Load(path));const auto* row=disk.Find(key);return row?row->strong:0;
}
int wmain(){
 {Fixture f;BindSyntheticMemory(f);f.Candidate();const auto* live=f.tip;
  f.tip->_FlushLearning();assert(f.tip->_memoryIo&&f.tip->_memoryIo->job.valid());
  // Records queued after cloning are retained, regardless of worker timing.
  f.tip->_engine.Learn("shijie","shi jie");f.tip->_lexicon.LearnWord("shi jie",L"世界");
  f.tip->_lexicon.LearnBigram("ni hao","shi jie",L"世界");WaitDone(f);
  assert(live==f.tip&&f.tip->_lexicon.PendingUserWords()==1&&f.tip->_engine.PendingLearn()==1);
  assert(DiskCount(f.tip->_userWordsPath,2,{"ni hao","你好"})==1);
  f.tip->_FlushLearning();WaitDone(f);assert(!f.tip->_lexicon.PendingUserWords()&&!f.tip->_engine.PendingLearn());
  assert(DiskCount(f.tip->_userWordsPath,2,{"shi jie","世界"})==1);
  assert(DiskCount(f.tip->_userBigramsPath,3,{"ni hao","shi jie","世界"})==1);++backgroundCases;}
 {Fixture f;BindSyntheticMemory(f);f.Candidate();f.tip->_FlushLearning();
  // An actual generation clear wins over an already-captured batch.
  assert(py::memory::ClearStoreFile(f.tip->_userWordsPath));f.tip->_QueueMemoryReload();WaitDone(f);
  assert(f.tip->_memoryReloadPending);f.tip->_memoryIo->retryAt=0;f.tip->_FlushLearning();WaitDone(f);
  assert(!f.tip->_memoryReloadPending&&!f.tip->_lexicon.PendingUserWords());
  assert(DiskCount(f.tip->_userWordsPath,2,{"ni hao","你好"})==0);++backgroundCases;}
 {Fixture f;BindSyntheticMemory(f);f.Candidate();
  // A replacement failure cannot acknowledge the live queue; retry is bounded.
  std::filesystem::create_directory(std::filesystem::u8path(f.tip->_userWordsPath));
  f.tip->_FlushLearning();WaitDone(f);assert(f.tip->_lexicon.PendingUserWords()==1);
  assert(f.tip->_memoryIo->failures&&f.tip->_memoryIo->retryAt>GetTickCount64());
  f.tip->_FlushLearning();assert(!f.tip->_memoryIo->job.valid());
  std::filesystem::remove(std::filesystem::u8path(f.tip->_userWordsPath));
  f.tip->_memoryIo->retryAt=0;f.tip->_FlushLearning();WaitDone(f);
  assert(!f.tip->_lexicon.PendingUserWords());assert(DiskCount(f.tip->_userWordsPath,2,{"ni hao","你好"})==1);++backgroundCases;}
 {Fixture f;BindSyntheticMemory(f);f.Candidate();f.tip->_FlushLearning();
  // Undo recorded after the clone remains pending until its own durable batch.
  const auto token=f.tip->_lastUndoToken;f.tip->_RequestLearningUndo(token);assert(f.tip->_undoResult=="undone");
  WaitDone(f);f.tip->_memoryIo->retryAt=0;f.tip->_FlushLearning();WaitDone(f);
  assert(DiskCount(f.tip->_userWordsPath,2,{"ni hao","你好"})==0);++backgroundCases;}
 {std::string path;{Fixture f;BindSyntheticMemory(f);path=f.tip->_userWordsPath;f.Candidate();f.tip->_FlushLearning();}
  assert(DiskCount(path,2,{"ni hao","你好"})==1);assert(g_cRefDll==0);++backgroundCases;}
 {Fixture f;BindSyntheticMemory(f);f.Candidate();f.tip->_FlushLearning();
  // A newer main-thread refresh makes the old worker snapshot unacceptable.
  assert(f.tip->_lexicon.LoadUserWords(f.tip->_userWordsPath));WaitDone(f);
  assert(!f.tip->_memoryIo->failures);f.tip->_FlushLearning();WaitDone(f);
  assert(DiskCount(f.tip->_userWordsPath,2,{"ni hao","你好"})==1);++backgroundCases;}
 printf("PASS %d background TIP memory cases; copy-only workers, no installed state\n",backgroundCases);
}
