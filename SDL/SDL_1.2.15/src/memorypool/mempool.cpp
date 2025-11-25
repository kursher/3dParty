#include "SDL_config.h"
#include "SDL_stdinc.h"
#include "mempool.h"
#include <stdio.h>
#include <malloc.h>
#include <memory.h>
#include <ctype.h>


#ifndef max
#define max(a,b)            (((a) > (b)) ? (a) : (b))
#endif









One_SpinLock::One_SpinLock()
{
	m_nValue = 0;
}

One_SpinLock::~One_SpinLock()
{
	Unlock();
}

void One_SpinLock::Lock()
{
	long nCount = 0;
	while ( InterlockedCompareExchange(&m_nValue, 1, 0) == 1 )
	{
		if ( nCount < 4 )
		{
		}
		else if ( nCount < 16 )
		{
			YieldProcessor();
		}
		else if ( nCount < 32 )
		{
			Sleep(0);
		}
		else
			Sleep(1);
	}
}

bool One_SpinLock::TryLock()
{
	return (InterlockedCompareExchange(&m_nValue, 1, 0) == 0);
}

void One_SpinLock::Unlock()
{
	InterlockedCompareExchange(&m_nValue, 0, 1);
}


One_CriticalSectionLock::One_CriticalSectionLock()
{
	InitializeCriticalSection(&m_nCriSetion);
}

One_CriticalSectionLock::~One_CriticalSectionLock()
{
	DeleteCriticalSection(&m_nCriSetion);
}

void One_CriticalSectionLock::Lock()
{
	EnterCriticalSection(&m_nCriSetion);
}

bool One_CriticalSectionLock::TryLock()
{
	return TryEnterCriticalSection(&m_nCriSetion) ? true : false;
}

void One_CriticalSectionLock::Unlock()
{
	LeaveCriticalSection(&m_nCriSetion);
}














MemoryPoolReportFunc_t One_BlockPool::g_ReportFunc = 0;

//-----------------------------------------------------------------------------
// Error reporting...  (debug only)
//-----------------------------------------------------------------------------

void One_BlockPool::SetErrorReportFunc( MemoryPoolReportFunc_t func )
{
	g_ReportFunc = func;
}

//-----------------------------------------------------------------------------
// Purpose: Constructor
//-----------------------------------------------------------------------------
One_BlockPool::One_BlockPool( int blockSize, int numElements, int growMode, const char *pszAllocOwner, int nAlignment )
{
	m_nAlignment = ( nAlignment != 0 ) ? nAlignment : 1;
	m_BlockSize = blockSize < sizeof(void*) ? sizeof(void*) : blockSize;
	m_BlockSize = AlignValue( m_BlockSize, m_nAlignment );
	m_BlocksPerBlob = numElements;
	m_PeakAlloc = 0;
	m_GrowMode = growMode;
	if ( !pszAllocOwner )
	{
		pszAllocOwner = __FILE__;
	}
	m_pszAllocOwner = pszAllocOwner;
	Init();
	//AddNewBlob();																			// hack here! 需要用时才预分配
}

//-----------------------------------------------------------------------------
// Purpose: Frees the memory contained in the mempool, and invalidates it for
//			any further use.
// Input  : *memPool - the mempool to shutdown
//-----------------------------------------------------------------------------
One_BlockPool::~One_BlockPool()
{
	if (m_BlocksAllocated > 0)
	{
		ReportLeaks();
	}
	Clear();
}


//-----------------------------------------------------------------------------
// Resets the pool
//-----------------------------------------------------------------------------
void One_BlockPool::Init()
{
	m_NumBlobs = 0;
	m_BlocksAllocated = 0;
	m_pHeadOfFreeList = 0;
	m_BlobHead.m_pNext = m_BlobHead.m_pPrev = &m_BlobHead;
}


//-----------------------------------------------------------------------------
// Frees everything
//-----------------------------------------------------------------------------
void One_BlockPool::Clear()
{
	CBlob *pNext;																			// Free everything..
	for( CBlob *pCur = m_BlobHead.m_pNext; pCur != &m_BlobHead; pCur = pNext )
	{
		pNext = pCur->m_pNext;
		free( pCur );
	}
	Init();
}

int One_BlockPool::Count() 
{ 
	return m_BlocksAllocated;																// returns number of allocated blocks
}

int One_BlockPool::PeakCount() 
{ 
	return m_PeakAlloc; 
}

//-----------------------------------------------------------------------------
// Purpose: Reports memory leaks 
//-----------------------------------------------------------------------------
void One_BlockPool::ReportLeaks()
{
	if (!g_ReportFunc)
		return;

	g_ReportFunc("Memory leak: mempool blocks left in memory: %d\n", m_BlocksAllocated);
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void One_BlockPool::AddNewBlob()
{
	int sizeMultiplier;
	if( m_GrowMode == GROW_SLOW )
	{
		sizeMultiplier = 1;
	}
	else
	{
		if ( m_GrowMode == GROW_NONE )
		{
			if( m_NumBlobs != 0 )															// Can only have one allocation when we're in this mode
			{
				return;																		//Assert( !"CMemoryPool::AddNewBlob: mode == GROW_NONE" );
			}
		}

		sizeMultiplier = m_NumBlobs + 1;													// GROW_FAST and GROW_NONE use this.
	}

	int nElements = m_BlocksPerBlob * sizeMultiplier;										// maybe use something other than malloc?
	int blobSize = m_BlockSize * nElements;
	CBlob *pBlob = (CBlob*)malloc( sizeof(CBlob) - 1 + blobSize + ( m_nAlignment - 1 ) );

	pBlob->m_NumBytes = blobSize;															// Link it in at the end of the blob list.
	pBlob->m_pNext = &m_BlobHead;
	pBlob->m_pPrev = pBlob->m_pNext->m_pPrev;
	pBlob->m_pNext->m_pPrev = pBlob->m_pPrev->m_pNext = pBlob;

	m_pHeadOfFreeList = AlignValue( pBlob->m_Data, m_nAlignment );							// setup the free list

	void **newBlob = (void**)m_pHeadOfFreeList;
	for (int j = 0; j < nElements-1; j++)
	{
		newBlob[0] = (char*)newBlob + m_BlockSize;
		newBlob = (void**)newBlob[0];
	}

	newBlob[0] = NULL;																		// null terminate list
	m_NumBlobs++;
}


void* One_BlockPool::Alloc()
{
	return Alloc( m_BlockSize );
}


void* One_BlockPool::AllocZero()
{
	return AllocZero( m_BlockSize );
}


//-----------------------------------------------------------------------------
// Purpose: Allocs a single block of memory from the pool.  
// Input  : amount - 
//-----------------------------------------------------------------------------
void *One_BlockPool::Alloc( size_t amount )
{
	void *returnBlock;

	if ( amount > (unsigned int)m_BlockSize )
		return NULL;

	if( !m_pHeadOfFreeList )
	{
		if( m_GrowMode == GROW_NONE )														// returning NULL is fine in GROW_NONE
		{
			return NULL;																	//Assert( !"CMemoryPool::Alloc: tried to make new blob with GROW_NONE" );
		}

		AddNewBlob();																		// overflow
		if( !m_pHeadOfFreeList )															// still failure, error out
		{
			return NULL;																	//Assert( !"CMemoryPool::Alloc: ran out of memory" );
		}
	}
	m_BlocksAllocated++;
	m_PeakAlloc = max(m_PeakAlloc, m_BlocksAllocated);
	returnBlock = m_pHeadOfFreeList;
	m_pHeadOfFreeList = *((void**)m_pHeadOfFreeList);										// move the pointer the next block

	return returnBlock;
}

//-----------------------------------------------------------------------------
// Purpose: Allocs a single block of memory from the pool, zeroes the memory before returning
// Input  : amount - 
//-----------------------------------------------------------------------------
void *One_BlockPool::AllocZero( size_t amount )
{
	void *mem = Alloc( amount );
	if ( mem )
	{
		memset( mem, 0x00, amount );
	}
	return mem;
}

//-----------------------------------------------------------------------------
// Purpose: Frees a block of memory
// Input  : *memBlock - the memory to free
//-----------------------------------------------------------------------------
void One_BlockPool::Free( void *memBlock )
{
	if ( !memBlock )
		return;																				// trying to delete NULL pointer, ignore

	m_BlocksAllocated--;
	*((void**)memBlock) = m_pHeadOfFreeList;												// make the block point to the first item in the list
	m_pHeadOfFreeList = memBlock;															// the list head is now the new block
}












One_BlockPoolMT::One_BlockPoolMT(int blockSize, int numElements, int growMode, const char *pszAllocOwner, ELOCKTYPE nLockType) : One_BlockPool( blockSize, numElements, growMode, pszAllocOwner)
{ 
	if ( nLockType == ELT_SPINLOCK ) 
		m_pLockObject = (One_LockParent*)new One_SpinLock();	
	else if ( nLockType == ELT_CSLOCK )	
		m_pLockObject = (One_LockParent*)new One_CriticalSectionLock(); 
}

One_BlockPoolMT::~One_BlockPoolMT()
{
	if ( m_pLockObject )
		delete m_pLockObject; 
}

void* One_BlockPoolMT::Alloc()	
{
	m_pLockObject->Lock(); 
	void* pOut = One_BlockPool::Alloc();
	m_pLockObject->Unlock(); 
	return pOut;
}

void* One_BlockPoolMT::Alloc( size_t amount )	
{ 
	m_pLockObject->Lock();
	void* pOut = One_BlockPool::Alloc(amount); 
	m_pLockObject->Unlock();
	return pOut;
}

void* One_BlockPoolMT::AllocZero()	
{ 
	m_pLockObject->Lock();
	void* pOut = One_BlockPool::AllocZero();
	m_pLockObject->Unlock();
	return pOut;
}

void* One_BlockPoolMT::AllocZero( size_t amount )	
{ 
	m_pLockObject->Lock();  
	void* pOut = One_BlockPool::AllocZero(amount);
	m_pLockObject->Unlock(); 
	return pOut;
}

void One_BlockPoolMT::Free(void *pMem)
{
	m_pLockObject->Lock(); 
	One_BlockPool::Free(pMem); 
	m_pLockObject->Unlock();
}

void One_BlockPoolMT::Clear() 
{
	m_pLockObject->Lock();
	One_BlockPool::Clear();
	m_pLockObject->Unlock();
}





















One_MemoryPool::One_MemoryPool(size_t nFactor)
{
	if ( nFactor < 2 )																							// 少于2次幂
		nFactor = 2;

	m_nMaxPoolCount = 0;																						// 计算Block数量
	for ( int i = 0; i < 65535; i++ )
	{
		INT nValue = (INT)One_MemoryPool::PowInt(nFactor, i);
		if ( nValue <= 0 )
		{
			m_nMaxPoolCount = i;
			break;
		}
	}

	m_nFactor = nFactor;
	m_vMemBlock = (One_BlockPool**)malloc(m_nMaxPoolCount * sizeof(One_BlockPool*));							// 初始化内存池块

	for ( size_t i =  0; i < m_nMaxPoolCount; i++ )
	{
		size_t nBlockSize = nFactor * PowInt(nFactor, i);
		m_vMemBlock[i] = new One_BlockPoolMT((int)nBlockSize, 10, GROW_FAST, NULL, ELT_SPINLOCK);
	}
}

One_MemoryPool::~One_MemoryPool()
{
	if ( m_vMemBlock )
	{
		for ( size_t i = 0; i < m_nMaxPoolCount; i++ )
		{
			if ( m_vMemBlock[i] )
				delete m_vMemBlock[i];
		}

		free(m_vMemBlock);
	}
}

void* One_MemoryPool::Alloc(size_t amount)
{
	size_t newamount = amount + (sizeof(byte) + sizeof(ULONG));												// 加上一位索引位和内存长度位
	size_t nIndex = GetMemPoolIndex(m_nFactor, newamount);
	if ( nIndex >= m_nMaxPoolCount )																		// 超出索引
		return NULL;
	else
	{
		byte* pData = (byte*)m_vMemBlock[nIndex]->Alloc(newamount);
		if ( pData )
		{
			*pData = (byte)nIndex;																			// 首字节写入索引
			*(ULONG*)(pData + sizeof(byte)) = amount;														// 写入内存长度
			return pData + (sizeof(byte) + sizeof(ULONG));													// 返回数据段指针
		}
		else
			return NULL;
	}
}

void* One_MemoryPool::AllocZero(size_t amount)
{
	size_t newamount = amount + (sizeof(byte) + sizeof(ULONG));												// 加上一位索引位和内存长度位
	size_t nIndex = GetMemPoolIndex(m_nFactor, newamount);
	if ( nIndex >= m_nMaxPoolCount )																		// 超出索引
		return NULL;
	else
	{
		byte* pData = (byte*)m_vMemBlock[nIndex]->AllocZero(newamount);
		if ( pData )
		{
			*pData = (byte)nIndex;																			// 首字节写入索引
			*(ULONG*)(pData + sizeof(byte)) = amount;														// 写入内存长度
			return pData + (sizeof(byte) + sizeof(ULONG));													// 返回数据段指针
		}
		else
			return NULL;
	}
}

void One_MemoryPool::Free(void* pMem)
{
	if ( pMem )
	{
		byte* pData = (byte*)pMem - (sizeof(byte) + sizeof(ULONG));
		byte nIndex = *pData;
		if ( nIndex < m_nMaxPoolCount )
		{
			m_vMemBlock[nIndex]->Free(pData);
		}
	}
}

ULONG  One_MemoryPool::GetMemorySize(void* pMem)
{
	return *(ULONG*)((byte*)pMem - sizeof(ULONG));														// 获取内存的size
}

size_t One_MemoryPool::PowInt(size_t nValue, size_t nCount)
{
	size_t nOut = 1;
	for ( size_t i = 0; i < nCount; i++ )
		nOut *= nValue;

	return nOut;
}

size_t One_MemoryPool::GetMemPoolIndex(size_t nFactor, size_t nMemSize)
{
	size_t nOut = -1;
	while ( TRUE )
	{
		nMemSize /= nFactor;
		nOut++;
		if ( nMemSize == 0 )
		{
			break;
		}
	}

	return nOut;
}
















#ifndef HAVE_MALLOC



One_MemoryPool		g_nMemPool;

void * SDLCALL SDL_malloc(size_t size)
{
	return g_nMemPool.Alloc(size);
}

void * SDLCALL SDL_calloc(size_t nmemb, size_t size)
{
	return g_nMemPool.Alloc(nmemb * size);
}

void * SDLCALL SDL_realloc(void *mem, size_t size)
{
	if ( !mem )
		return g_nMemPool.Alloc(size);
	else
	{
		void* pNewAddr = g_nMemPool.Alloc(size);
		if ( pNewAddr )
		{
			memcpy(pNewAddr, mem, min(g_nMemPool.GetMemorySize(mem), size));							// 拷贝数据到新内存
			g_nMemPool.Free(mem);																		// 释放旧内存
		}

		return pNewAddr;
	}
}

void SDLCALL SDL_free(void *mem)
{
	return g_nMemPool.Free(mem);
}


#endif


