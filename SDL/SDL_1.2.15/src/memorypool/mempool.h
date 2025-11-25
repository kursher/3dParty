#ifndef ONE_MEMPOOL_H
#define ONE_MEMPOOL_H

#ifdef _WIN32
#pragma once
#endif

#include <stdio.h>
#include <windows.h>

#define ALIGN_VALUE( val, alignment ) ( ( val + alignment - 1 ) & ~( alignment - 1 ) ) //  need macro for constant expression

template <typename T>
inline T AlignValue( T val, unsigned alignment )
{
	return (T)( ( (uintptr_t)val + alignment - 1 ) & ~( alignment - 1 ) );
}








enum	ELOCKTYPE
{
	ELT_SPINLOCK = 0,
	ELT_CSLOCK = 1
};

class One_LockParent
{
public:
						One_LockParent(){};
	virtual				~One_LockParent(){};
	virtual	void		Lock(){};
	virtual	bool		TryLock(){ return false; };
	virtual	void		Unlock(){};
};

class One_SpinLock : One_LockParent
{
public:
						One_SpinLock();
	virtual				~One_SpinLock();

	virtual	void		Lock();
	virtual	bool		TryLock();
	virtual	void		Unlock();

private:
	volatile	long	m_nValue;
};

class One_CriticalSectionLock : One_LockParent
{
public:
						One_CriticalSectionLock();
	virtual				~One_CriticalSectionLock();

	virtual	void		Lock();
	virtual	bool		TryLock();
	virtual	void		Unlock();

private:
	CRITICAL_SECTION	m_nCriSetion;
};











//-----------------------------------------------------------------------------
// Purpose: Optimized pool memory allocator
//-----------------------------------------------------------------------------

typedef void (*MemoryPoolReportFunc_t)( char const* pMsg, ... );
enum EMEMORYGROWTYPE
{
	GROW_NONE = 0,		// Don't allow new blobs.
	GROW_FAST = 1,		// New blob size is numElements * (i+1)  (ie: the blocks it allocates get larger and larger each time it allocates one).
	GROW_SLOW = 2		// New blob size is numElements.
};

class One_BlockPool															// Ways the memory pool can grow when it needs to make a new blob.
{
public:
						One_BlockPool( int blockSize, int numElements, int growMode = GROW_FAST, const char *pszAllocOwner = NULL, int nAlignment = 0 );
	virtual				~One_BlockPool();

	virtual	void*		Alloc();											// Allocate the element size you specified in the constructor.
	virtual	void*		Alloc( size_t amount );
	virtual	void*		AllocZero();										// Allocate the element size you specified in the constructor, zero the memory before construction
	virtual	void*		AllocZero( size_t amount );
	virtual	void		Free(void *pMem);

	virtual	void		Clear();											// Frees everything
	virtual	int			Count();											// returns number of allocated blocks
	virtual	int			PeakCount();
	static void			SetErrorReportFunc( MemoryPoolReportFunc_t func );	// Error reporting... 

protected:
	class CBlob
	{
	public:
		CBlob			*m_pPrev, *m_pNext;
		int				m_NumBytes;											// Number of bytes in this blob.
		char			m_Data[1];
	};

	void				Init();												// Resets the pool
	void				AddNewBlob();
	void				ReportLeaks();


protected:
	int					m_BlockSize;
	int					m_BlocksPerBlob;
	int					m_GrowMode;											// GROW_ enum.

	CBlob				m_BlobHead;											// FIXME: Change m_ppMemBlob into a growable array?
	void				*m_pHeadOfFreeList;
	int					m_BlocksAllocated;
	int					m_PeakAlloc;
	unsigned short		m_nAlignment;
	unsigned short		m_NumBlobs;
	const char *		m_pszAllocOwner;

	static MemoryPoolReportFunc_t g_ReportFunc;
};




class One_BlockPoolMT : public One_BlockPool
{
public:
						One_BlockPoolMT(int blockSize, int numElements, int growMode = GROW_FAST, const char *pszAllocOwner = NULL, ELOCKTYPE nLockType = ELT_SPINLOCK);
	virtual				~One_BlockPoolMT();

	virtual	void*		Alloc();
	virtual	void*		Alloc( size_t amount );
	virtual	void*		AllocZero();
	virtual	void*		AllocZero( size_t amount );
	virtual	void		Free(void *pMem);
	virtual	void		Clear();											// Frees everything

private:
	One_LockParent*		m_pLockObject;
};





//-----------------------------------------------------------------------------
// AllocMemoryFormat:
// [BYTE]			SizeIndex				Use For Free Memory Fast 
// [ULONG]			DataSize				Use For Compare Copy
// [BYTE[Any]]		Data					Return To User
//-----------------------------------------------------------------------------
class One_MemoryPool
{
public:
						One_MemoryPool(size_t nFactor = 4);
						~One_MemoryPool();

	void*				Alloc(size_t amount);
	void*				AllocZero(size_t amount);
	void				Free(void* pMem);
	ULONG				GetMemorySize(void* pMem);														// 获取内存分配时的大小

	static size_t		PowInt(size_t nValue, size_t nCount);
	static size_t		GetMemPoolIndex(size_t nFactor, size_t nMemSize);
	
protected:
	size_t				m_nFactor;
	size_t				m_nMaxPoolCount;
	One_BlockPool**		m_vMemBlock;
};




//-----------------------------------------------------------------------------
// Macros that make it simple to make a class use a fixed-size allocator
// Put DECLARE_FIXEDSIZE_ALLOCATOR in the private section of a class,
// Put DEFINE_FIXEDSIZE_ALLOCATOR in the CPP file
//-----------------------------------------------------------------------------
#define DECLARE_FIXEDSIZE_ALLOCATOR( _class )									\
	public:																		\
		inline void* operator new( size_t size ) { return s_Allocator.Alloc(size); }   \
		inline void* operator new( size_t size, int nBlockUse, const char *pFileName, int nLine ) { return s_Allocator.Alloc(size); }   \
		inline void  operator delete( void* p ) { s_Allocator.Free(p); }		\
		inline void  operator delete( void* p, int nBlockUse, const char *pFileName, int nLine ) { s_Allocator.Free(p); }   \
	private:																		\
		static   One_BlockPool   s_Allocator
    
#define DEFINE_FIXEDSIZE_ALLOCATOR( _class, _initsize, _grow )					\
	One_BlockPool   _class::s_Allocator(sizeof(_class), _initsize, _grow, #_class " pool")

#define DEFINE_FIXEDSIZE_ALLOCATOR_ALIGNED( _class, _initsize, _grow, _alignment )		\
	One_BlockPool   _class::s_Allocator(sizeof(_class), _initsize, _grow, #_class " pool", _alignment )




#define DECLARE_FIXEDSIZE_ALLOCATOR_MT( _class )									\
	public:																		\
	   inline void* operator new( size_t size ) { return s_Allocator.Alloc(size); }   \
	   inline void* operator new( size_t size, int nBlockUse, const char *pFileName, int nLine ) { return s_Allocator.Alloc(size); }   \
	   inline void  operator delete( void* p ) { s_Allocator.Free(p); }		\
	   inline void  operator delete( void* p, int nBlockUse, const char *pFileName, int nLine ) { s_Allocator.Free(p); }   \
	private:																		\
		static   One_BlockPoolMT   s_Allocator

#define DEFINE_FIXEDSIZE_ALLOCATOR_MT( _class, _initsize, _grow )					\
	One_BlockPoolMT   _class::s_Allocator(sizeof(_class), _initsize, _grow, #_class " pool")




//-----------------------------------------------------------------------------
// Macros that make it simple to make a class use a fixed-size allocator
// This version allows us to use a memory pool which is externally defined...
// Put DECLARE_FIXEDSIZE_ALLOCATOR_EXTERNAL in the private section of a class,
// Put DEFINE_FIXEDSIZE_ALLOCATOR_EXTERNAL in the CPP file
//-----------------------------------------------------------------------------

#define DECLARE_FIXEDSIZE_ALLOCATOR_EXTERNAL( _class )							\
   public:																		\
      inline void* operator new( size_t size )  { return s_pAllocator->Alloc(size); }   \
      inline void* operator new( size_t size, int nBlockUse, const char *pFileName, int nLine )  { return s_pAllocator->Alloc(size); }   \
      inline void  operator delete( void* p )   { s_pAllocator->Free(p); }		\
   private:																		\
      static   One_BlockPool*   s_pAllocator

#define DEFINE_FIXEDSIZE_ALLOCATOR_EXTERNAL( _class, _allocator )				\
   One_BlockPool*   _class::s_pAllocator = _allocator



#endif // MEMPOOL_H
