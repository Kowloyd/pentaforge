#pragma once
/** Counts heap use on the calling thread while a guard is alive (glibc only). */
struct AllocationGuard
{
    AllocationGuard();
    ~AllocationGuard();
    int count() const;
    static bool supported();
};
