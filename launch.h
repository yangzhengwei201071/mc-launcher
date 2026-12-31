/* launch.h */
#ifndef LAUNCH_H
#define LAUNCH_H

int launch_minecraft(const char *mc_dir,
                     const char *version,
                     const char *username,
                     const char *java_path,
                     const char *natives_dir);
int launch_minecraft_with_memory(const char *mc_dir,
                                 const char *version,
                                 const char *username,
                                 const char *java_path,
                                 const char *natives_dir,
                                 const char *max_memory);

#endif

