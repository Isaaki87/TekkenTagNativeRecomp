// ENSAMBLAJE training adapter only. Not linked into B or C; no guest or pacer changes.
extern "C" int __llvm_profile_write_file();
int ttnr_write_training_profile() { return __llvm_profile_write_file(); }
