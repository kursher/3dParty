#include "SDL_config.h"
#include "SDL_stdinc.h"
#include "One_MemPool.h"






One_LockParent::One_LockParent()
{

}

One_LockParent::~One_LockParent()
{

}

void One_LockParent::Lock()
{ 
	/*printf("Owner\n");*/
}

bool One_LockParent::TryLock()
{ 
	/*printf("Owner\n");*/ 
	return false; 
}

void One_LockParent::Unlock()
{ 
	/*printf("Owner\n");*/
}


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
		else
		{
			YieldProcessor();
		}
		//if ( nCount < 4 )
		//{
		//}
		//else if ( nCount < 16 )
		//{
		//	YieldProcessor();
		//}
		//else if ( nCount < 32 )
		//{
		//	Sleep(0);
		//}
		//else
		//	Sleep(1);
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









One_BlockPool::One_BlockPool(size_t blockSize)
{
	m_nBlockSize = blockSize;
	m_vFreeList = NULL;
	m_vAllocList = NULL;
}

One_BlockPool::~One_BlockPool()
{
	tagBLOCKMEMFORMAT* pTmp = NULL;
	while ( m_vAllocList )
	{
		pTmp = m_vAllocList->pNext;
		free(m_vAllocList);
		m_vAllocList = pTmp;
	}
}

void* One_BlockPool::Alloc()
{
	tagBLOCKMEMFORMAT* pOut = NULL;
	if ( m_vFreeList )
	{
		pOut = m_vFreeList + 1;
		m_vFreeList = m_vFreeList->pNext;
	}
	else
	{
		pOut = (tagBLOCKMEMFORMAT*)malloc(sizeof(tagBLOCKMEMFORMAT) + m_nBlockSize);
		if ( pOut )
		{
			pOut->pNext = m_vAllocList;
			m_vAllocList = pOut;
			++pOut;														// 返回用户内存段
		}
	}

	return pOut;
}

void* One_BlockPool::AllocZero()
{
	void* pData = Alloc();
	if ( pData )
	{
		memset(pData, 0, m_nBlockSize);
	}

	return pData;
}

void One_BlockPool::Free(void *pMem)
{
	if ( !pMem )
		return;

	((tagBLOCKMEMFORMAT*)pMem - 1)->pNext = m_vFreeList;				// ((tagBLOCKMEMFORMAT*)pMem - 1)	为获取真实地址
	m_vFreeList = ((tagBLOCKMEMFORMAT*)pMem - 1);
}











One_BlockPoolMT::One_BlockPoolMT(size_t blockSize, ELOCKTYPE nLockType) : One_BlockPool( blockSize )
{
	if ( nLockType == ELT_SPINLOCK ) 
		m_pLockObject = (One_LockParent*)new One_SpinLock();	
	else if ( nLockType == ELT_CSLOCK )	
		m_pLockObject = (One_LockParent*)new One_CriticalSectionLock(); 
	else
		m_pLockObject = new One_LockParent();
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

void* One_BlockPoolMT::AllocZero()	
{ 
	m_pLockObject->Lock();
	void* pOut = One_BlockPool::AllocZero();
	m_pLockObject->Unlock();
	return pOut;
}

void One_BlockPoolMT::Free(void *pMem)
{
	m_pLockObject->Lock(); 
	One_BlockPool::Free(pMem); 
	m_pLockObject->Unlock();
}


















One_MemoryPool::One_MemoryPool(size_t nFactor, bool bMutilThread)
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
		m_vMemBlock[i] = new One_BlockPoolMT((int)nBlockSize, bMutilThread ? ELT_SPINLOCK : ELT_NOLOCK);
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
	size_t newamount = (sizeof(tagPOOLMEMFORMAT)) + amount;												// 加上一位索引位和内存长度位
	size_t nIndex = GetMemPoolIndex(m_nFactor, newamount);
	if ( nIndex < m_nMaxPoolCount )																		// 没超出索引
	{
		tagPOOLMEMFORMAT* pData = (tagPOOLMEMFORMAT*)m_vMemBlock[nIndex]->Alloc();
		if ( pData )
		{
			pData->nPoolIndex = nIndex;																	// 首字节写入索引
			pData->nDataSize = amount;																	// 写入内存长度
			return ++pData;																				// 返回数据段指针
		}
		else
			return NULL;
	}
	else
	{
		return NULL;
	}
}

void* One_MemoryPool::AllocZero(size_t amount)
{
	size_t newamount = (sizeof(tagPOOLMEMFORMAT)) + amount;												// 加上一位索引位和内存长度位
	size_t nIndex = GetMemPoolIndex(m_nFactor, newamount);
	if ( nIndex < m_nMaxPoolCount )																		// 没超出索引
	{
		tagPOOLMEMFORMAT* pData = (tagPOOLMEMFORMAT*)m_vMemBlock[nIndex]->AllocZero();
		if ( pData )
		{
			pData->nPoolIndex = nIndex;																	// 首字节写入索引
			pData->nDataSize = amount;																	// 写入内存长度
			return ++pData;																				// 返回数据段指针
		}
		else
			return NULL;
	}
	else
		return NULL;
}

void One_MemoryPool::Free(void* pMem)
{
	if ( pMem )
	{
		byte nIndex = ((tagPOOLMEMFORMAT*)pMem - 1)->nPoolIndex;
		if ( nIndex < m_nMaxPoolCount )
		{
			m_vMemBlock[nIndex]->Free(((tagPOOLMEMFORMAT*)pMem - 1));
		}
	}
}

ULONG  One_MemoryPool::GetMemorySize(void* pMem)
{
	return ((tagPOOLMEMFORMAT*)pMem - 1)->nDataSize;											// 获取内存的size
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



One_MemoryPool		g_nMemPool(8, true);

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

