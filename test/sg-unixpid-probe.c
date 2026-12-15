/* For test/taskmgr-check.sh: does this wine-sg give a process's Linux PID
 * (wine-sg 8882, NtQueryInformationProcess class 1003)? Prints it, or "none". */
#include <windows.h>
#include <winternl.h>
#include <stdio.h>
int main(void)
{
    int upid = 0;
    if (!NtQueryInformationProcess(GetCurrentProcess(), (PROCESSINFOCLASS)1003, &upid, sizeof(upid), NULL) && upid > 0)
        printf("%d\n", upid);
    else
        printf("none\n");
    return 0;
}
