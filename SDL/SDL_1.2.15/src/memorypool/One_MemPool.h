#ifndef ONE_MEMPOOL_H_H
#define ONE_MEMPOOL_H_H

#include <stdio.h>
#include <windows.h>









//--------------------------------------------------------------------------------------
//	Need: 30
//	Pool Alloc: 35
//	Block Alloc: 39
//--------------------------------------------------------------------------------------

#pragma pack(push, 1)
struct tagBLOCKMEMFORMAT 
{
	tagBLOCKMEMFORMAT*		pNext;
	//BYTE					nPoolSizeIndex;
	//ULONG					nDataSize;						//Use For Compare Copy
};

struct tagPOOLMEMFORMAT 
{
	//tagBLOCKMEMFORMAT*	pNext;
	BYTE					nPoolIndex;
	ULONG					nDataSize;						//Use For Compare Copy
};
#pragma pack(pop)


enum	ELOCKTYPE
{
	ELT_NOLOCK				= 0,
	ELT_SPINLOCK			= 1,
	ELT_CSLOCK				= 2
};








class One_LockParent
{
public:
							One_LockParent();
	virtual					~One_LockParent();
	virtual	void			Lock();
	virtual	bool			TryLock();
	virtual	void			Unlock();
};

class One_SpinLock : One_LockParent
{
public:
							One_SpinLock();
	virtual					~One_SpinLock();

	virtual	void			Lock();
	virtual	bool			TryLock();
	virtual	void			Unlock();

private:
	volatile	long		m_nValue;
};

class One_CriticalSectionLock : One_LockParent
{
public:
							One_CriticalSectionLock();
	virtual					~One_CriticalSectionLock();

	virtual	void			Lock();
	virtual	bool			TryLock();
	virtual	void			Unlock();

private:
	CRITICAL_SECTION		m_nCriSetion;
};














class One_BlockPool
{
public:
							One_BlockPool(size_t blockSize);
	virtual					~One_BlockPool();

	virtual	void*			Alloc();											// Allocate the element size you specified in the constructor.
	virtual	void*			AllocZero();										// Allocate the element size you specified in the constructor, zero the memory before construction
	virtual	void			Free(void *pMem);

protected:
	size_t					m_nBlockSize;
	tagBLOCKMEMFORMAT*		m_vAllocList;
	tagBLOCKMEMFORMAT*		m_vFreeList;
};


class One_BlockPoolMT : public One_BlockPool
{
public:
							One_BlockPoolMT(size_t blockSize, ELOCKTYPE nLockType = ELT_SPINLOCK);
	virtual					~One_BlockPoolMT();

	virtual	void*			Alloc();
	virtual	void*			AllocZero();
	virtual	void			Free(void *pMem);

private:
	One_LockParent*			m_pLockObject;
};


class One_MemoryPool
{
public:
							One_MemoryPool(size_t nFactor = 4, bool bMutilThread = true);
							~One_MemoryPool();

	void*					Alloc(size_t amount);
	void*					AllocZero(size_t amount);
	void					Free(void* pMem);
	ULONG					GetMemorySize(void* pMem);														// 获取内存分配时的大小

	static size_t			PowInt(size_t nValue, size_t nCount);
	static size_t			GetMemPoolIndex(size_t nFactor, size_t nMemSize);

protected:
	size_t					m_nFactor;
	size_t					m_nMaxPoolCount;
	One_BlockPool**			m_vMemBlock;
};


#endif