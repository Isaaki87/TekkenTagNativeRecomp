"""Own worker and descendants only. Kill-on-close supports cancellation without orphan compilers."""
import ctypes
def attach():
 k=ctypes.WinDLL('kernel32',use_last_error=True)
 class BASIC(ctypes.Structure):
  _fields_=[('user',ctypes.c_longlong),('job',ctypes.c_longlong),('flags',ctypes.c_uint32),('min',ctypes.c_size_t),('max',ctypes.c_size_t),('active',ctypes.c_uint32),('affinity',ctypes.c_size_t),('priority',ctypes.c_uint32),('scheduling',ctypes.c_uint32)]
 class IO(ctypes.Structure):_fields_=[(n,ctypes.c_ulonglong) for n in ['read','write','other','rb','wb','ob']]
 class EXT(ctypes.Structure):_fields_=[('basic',BASIC),('io',IO),('pml',ctypes.c_size_t),('jml',ctypes.c_size_t),('ppmu',ctypes.c_size_t),('pjmu',ctypes.c_size_t)]
 k.CreateJobObjectW.argtypes=[ctypes.c_void_p,ctypes.c_wchar_p];k.CreateJobObjectW.restype=ctypes.c_void_p
 k.SetInformationJobObject.argtypes=[ctypes.c_void_p,ctypes.c_int,ctypes.c_void_p,ctypes.c_uint32]
 k.AssignProcessToJobObject.argtypes=[ctypes.c_void_p,ctypes.c_void_p];k.GetCurrentProcess.restype=ctypes.c_void_p
 h=k.CreateJobObjectW(None,None);x=EXT();x.basic.flags=0x2000
 if not h or not k.SetInformationJobObject(h,9,ctypes.byref(x),ctypes.sizeof(x)) or not k.AssignProcessToJobObject(h,k.GetCurrentProcess()):raise ctypes.WinError(ctypes.get_last_error())
 # Deliberately retained until process exit. Not inherited by spawned tools.
 return h
