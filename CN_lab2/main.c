#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

HANDLE hSemaphore;
CRITICAL_SECTION cs;
HANDLE hEvent;

HANDLE hThreads[6];
DWORD threadIDs[6];
HANDLE hFile;
HANDLE hFileMapping;

const wchar_t* filename = L"shared_file.txt";

int shared_indexes[3] = { 0, 30000, 60000 };

typedef struct ThreadParams {
    int number_of_type;
    int visual_id;
    HANDLE hFileMapping;
    int* pSharedIndex;
} ThreadParams;

void ReadSingleFile(const wchar_t* fname) {
    FILE* file = _wfopen(fname, L"rb");
    if (!file) {
        wprintf(L"Failed to open file.\n");
        return;
    }

    printf("\n\nЧИТАННЯ ФАЙЛУ %ls\n", fname);
    char ch;
    while (fread(&ch, 1, 1, file) == 1) {
        if (ch != 0) {
            putchar(ch);
        }
    }
    fclose(file);
}


DWORD WINAPI ThreadFunction_NoSync(LPVOID param) {
    if (!param) return 1;
    ThreadParams param_ = *(ThreadParams*)param;
    WaitForSingleObject(hSemaphore, INFINITE);

    HANDLE hHeap = HeapCreate(0, 0, 0);
    char* pLocalBuf = (char*)HeapAlloc(hHeap, HEAP_ZERO_MEMORY, 100);
    char* pMemory = (char*)MapViewOfFile(param_.hFileMapping, FILE_MAP_ALL_ACCESS, 0, 0, 100000);

    if (!pLocalBuf || !pMemory) {
        ReleaseSemaphore(hSemaphore, 1, NULL);
        return 1;
    }

    for (int i = 1; i <= 500; i++) {
        int val = (param_.number_of_type > 0) ? i : -i;
        int len = sprintf_s(pLocalBuf, 100, "[Thread %d] %d\r\n", param_.visual_id, val);

        printf("%s", pLocalBuf);

        int current_idx = *(param_.pSharedIndex);

        Sleep(1); 

        if (current_idx >= 0 && current_idx + len < 100000) {
            memcpy(pMemory + current_idx, pLocalBuf, len);
            *(param_.pSharedIndex) = current_idx + len;
        }
    }

    UnmapViewOfFile(pMemory);
    HeapFree(hHeap, 0, pLocalBuf);
    HeapDestroy(hHeap);
    ReleaseSemaphore(hSemaphore, 1, NULL);
    return 0;
}

DWORD WINAPI ThreadFunction_EventSync(LPVOID param) {
    if (!param) return 1;
    ThreadParams param_ = *(ThreadParams*)param;
    WaitForSingleObject(hSemaphore, INFINITE);

    HANDLE hHeap = HeapCreate(0, 0, 0);
    char* pLocalBuf = (char*)HeapAlloc(hHeap, HEAP_ZERO_MEMORY, 100);
    char* pMemory = (char*)MapViewOfFile(param_.hFileMapping, FILE_MAP_ALL_ACCESS, 0, 0, 100000);

    if (!pLocalBuf || !pMemory) {
        ReleaseSemaphore(hSemaphore, 1, NULL);
        return 1;
    }

    WaitForSingleObject(hEvent, INFINITE);

    for (int i = 1; i <= 500; i++) {
        int val = (param_.number_of_type > 0) ? i : -i;
        int len = sprintf_s(pLocalBuf, 100, "[Thread %d] %d\r\n", param_.visual_id, val);
        printf("%s", pLocalBuf);

        int current_idx = *(param_.pSharedIndex);
        if (current_idx >= 0 && current_idx + len < 100000) {
            memcpy(pMemory + current_idx, pLocalBuf, len);
            *(param_.pSharedIndex) = current_idx + len;
        }
    }

    SetEvent(hEvent);

    UnmapViewOfFile(pMemory);
    HeapFree(hHeap, 0, pLocalBuf);
    HeapDestroy(hHeap);
    ReleaseSemaphore(hSemaphore, 1, NULL);
    return 0;
}

DWORD WINAPI ThreadFunction_CriticalSectionSync(LPVOID param) {
    if (!param) return 1;
    ThreadParams param_ = *(ThreadParams*)param;
    WaitForSingleObject(hSemaphore, INFINITE);

    HANDLE hHeap = HeapCreate(0, 0, 0);
    char* pLocalBuf = (char*)HeapAlloc(hHeap, HEAP_ZERO_MEMORY, 100);
    char* pMemory = (char*)MapViewOfFile(param_.hFileMapping, FILE_MAP_ALL_ACCESS, 0, 0, 100000);

    if (!pLocalBuf || !pMemory) {
        ReleaseSemaphore(hSemaphore, 1, NULL);
        return 1;
    }

    EnterCriticalSection(&cs);

    for (int i = 1; i <= 500; i++) {
        int val = (param_.number_of_type > 0) ? i : -i;
        int len = sprintf_s(pLocalBuf, 100, "[Thread %d] %d\r\n", param_.visual_id, val);
        printf("%s", pLocalBuf);

        int current_idx = *(param_.pSharedIndex);
        if (current_idx >= 0 && current_idx + len < 100000) {
            memcpy(pMemory + current_idx, pLocalBuf, len);
            *(param_.pSharedIndex) = current_idx + len;
        }
    }

    LeaveCriticalSection(&cs);

    UnmapViewOfFile(pMemory);
    HeapFree(hHeap, 0, pLocalBuf);
    HeapDestroy(hHeap);
    ReleaseSemaphore(hSemaphore, 1, NULL);
    return 0;
}

void CreatePairThreads(int sync_type, int index, int* pSharedIndex) {
    ThreadParams* params = (ThreadParams*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, 2 * sizeof(ThreadParams));
    if (!params) return;

    params[0].number_of_type = 1;
    params[0].visual_id = 1;
    params[0].hFileMapping = hFileMapping;
    params[0].pSharedIndex = pSharedIndex;

    params[1].number_of_type = -1;
    params[1].visual_id = 2;
    params[1].hFileMapping = hFileMapping;
    params[1].pSharedIndex = pSharedIndex;

    LPTHREAD_START_ROUTINE threadFunc = NULL;
    if (sync_type == -1) threadFunc = ThreadFunction_NoSync;
    else if (sync_type == 0) threadFunc = ThreadFunction_EventSync;
    else threadFunc = ThreadFunction_CriticalSectionSync;

    for (int i = 0; i < 2; i++) {
        hThreads[index + i] = CreateThread(
            NULL, 0, threadFunc, &params[i], CREATE_SUSPENDED, &threadIDs[index + i]
        );

        if (hThreads[index + i] != NULL) {
            if (params[i].number_of_type > 0) {
                SetThreadPriority(hThreads[index + i], THREAD_PRIORITY_ABOVE_NORMAL);
            }
            else {
                SetThreadPriority(hThreads[index + i], THREAD_PRIORITY_BELOW_NORMAL);
            }
            ResumeThread(hThreads[index + i]);
        }
    }
}

int main() {
    hSemaphore = CreateSemaphore(NULL, 2, 2, NULL);
    if (!hSemaphore) return 1;

    InitializeCriticalSection(&cs);

    hEvent = CreateEvent(NULL, FALSE, TRUE, NULL);
    if (!hEvent) return 1;

    hFile = CreateFile(filename, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);

    if (hFile == INVALID_HANDLE_VALUE) {
        printf("Error creating file! Code: %lu\n", GetLastError());
        system("pause");
        return 1;
    }

    LARGE_INTEGER fileSize;
    fileSize.QuadPart = 100000;
    SetFilePointerEx(hFile, fileSize, NULL, FILE_BEGIN);
    SetEndOfFile(hFile);

    hFileMapping = CreateFileMapping(hFile, NULL, PAGE_READWRITE, 0, 100000, NULL);

    if (hFileMapping == NULL) {
        printf("Error creating mapping! Code: %lu\n", GetLastError());
        CloseHandle(hFile);
        system("pause");
        return 1;
    }

    printf("\nSTARTING NO SYNC PAIR\n");
    CreatePairThreads(-1, 0, &shared_indexes[0]);
    WaitForMultipleObjects(2, &hThreads[0], TRUE, INFINITE);

    printf("\n\nSTARTING EVENT SYNC PAIR \n");
    CreatePairThreads(0, 2, &shared_indexes[1]);
    WaitForMultipleObjects(2, &hThreads[2], TRUE, INFINITE);

    printf("\n\nSTARTING CRITICAL SECTION PAIR\n");
    CreatePairThreads(1, 4, &shared_indexes[2]);
    WaitForMultipleObjects(2, &hThreads[4], TRUE, INFINITE);

    for (int i = 0; i < 6; i++) {
        if (hThreads[i]) CloseHandle(hThreads[i]);
    }

    CloseHandle(hFileMapping);
    CloseHandle(hFile);
    CloseHandle(hSemaphore);
    CloseHandle(hEvent);
    DeleteCriticalSection(&cs);

    ReadSingleFile(filename);

    system("pause");
    return 0;
}