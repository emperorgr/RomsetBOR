/*
 * RomsetBOR - save states: the pak cache's own file handle. Included at the
 * end of an extra engine's filecache.c.
 */
int fb_filecache_state_get_fd(void)
{
    return real_pakfd;
}

void fb_filecache_state_set_fd(int fd)
{
    real_pakfd = fd;
}
