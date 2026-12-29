/* cache.h                                                 -*- C++ -*-
 *   by Trinity Quirk <tquirk@ymb.net>
 *
 * CuddlyGL OpenGL widget toolkit
 * Copyright (C) 2017-2026  Trinity Annabelle Quirk
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
 *
 *
 * This file contains a template class for doing cache hashes for
 * arbitrary types of objects.
 *
 * Things to do
 *
 */

#ifndef __INC_CUDDLY_CACHE_H__
#define __INC_CUDDLY_CACHE_H__

#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

#include <cstdint>
#include <algorithm>
#include <functional>
#include <string>
#include <unordered_map>
#include <typeinfo>
#include <iostream>
#include <sstream>
#include <iomanip>
#include <stdexcept>
#include <chrono>

#include <thread>
#include <mutex>
#include <condition_variable>

template <typename T>
struct noop_cleanup
{
    void operator()(T& o) { return; }
};

template <typename obj_type, typename key_type>
struct noop_expire_check
{
    bool operator()(key_type k, const obj_type& o) { return true; }
};

template <typename obj_type,
          typename cleanup = noop_cleanup<obj_type>,
          typename key_type = uint64_t,
          typename expire_check = noop_expire_check<obj_type, key_type> >
class BasicCache
{
  protected:
    typedef BasicCache<obj_type, cleanup, key_type, expire_check> _bct;
    typedef std::chrono::steady_clock _bc_time;
    typedef std::chrono::time_point<typename _bct::_bc_time> _bc_tpoint;
    typedef struct object_timeval_tag
    {
        _bc_tpoint lastused;
        obj_type obj;
    }
    _bcos_t;
    typedef std::unordered_map<key_type, typename _bct::_bcos_t> _bcom_t;

    struct bc_expire_check
    {
        bool operator()(key_type k, const obj_type& o)
            {
                std::function<bool(key_type, const obj_type&)> expire_func
                    = expire_check();
                return expire_func(k, o);
            }
    };
    typedef std::function<bool(key_type, const obj_type&)> expire_func_type;

    struct bc_cleanup
    {
        void operator()(typename _bct::_bcos_t& val)
            {
                std::function<void(obj_type&)> cleanup_func = cleanup();
                cleanup_func(val.obj);
            }
    };
    typedef std::function<void(typename _bct::_bcos_t&)> clean_func_type;

    const static int PRUNE_INTERVAL = 600000;   /* milliseconds */
    const static int PRUNE_LIFETIME = 1200000;  /* milliseconds */

    typename _bct::_bcom_t _bc_map;
    int prune_interval, prune_lifetime;
    std::thread prune_thread;
    bool reaper_started, exit_flag;
    std::mutex map_mutex, exit_mutex;
    std::condition_variable exit_cond;

    static void prune_worker(_bct *bc)
        {
            _bc_tpoint limit;
            std::chrono::milliseconds sleep_timeout(bc->prune_interval);
            std::chrono::milliseconds obj_lifetime(bc->prune_lifetime);
            typename _bct::_bcom_t::iterator i, j;
            typename _bct::expire_func_type expire_func = bc_expire_check();
            typename _bct::clean_func_type cleanup_func = bc_cleanup();

            for (;;)
            {
                {
                    std::unique_lock lock(bc->exit_mutex);
                    if (bc->exit_flag)
                        break;
                    if (bc->exit_cond.wait_for(lock, sleep_timeout)
                        != std::cv_status::timeout)
                        continue;
                }
                limit = _bc_time::now() - obj_lifetime;
                {
                    std::unique_lock lock(bc->map_mutex);
                    i = bc->_bc_map.begin();
                    do
                        if (i->second.lastused >= limit
                            && expire_func(i->first, i->second.obj))
                        {
                            j = i++;
                            cleanup_func(j->second);
                            bc->_bc_map.erase(j);
                        }
                        else
                            ++i;
                    while (i != bc->_bc_map.end());
                }
            }
        };

  public:
    BasicCache(int interval = _bct::PRUNE_INTERVAL,
               int lifetime = _bct::PRUNE_LIFETIME)
        : _bc_map(), map_mutex(), exit_mutex(), exit_cond()
        {
            this->prune_interval = std::max(interval, 0);
            this->prune_lifetime = std::max(lifetime, 0);
            this->exit_flag = false;
            if (this->prune_interval != 0 && this->prune_lifetime != 0)
            {
                this->prune_thread = std::thread(this->prune_worker, this);
                this->reaper_started = true;
            }
            else
                this->reaper_started = false;
        };
    ~BasicCache()
        {
            if (this->reaper_started)
            {
                {
                    std::unique_lock lock(this->exit_mutex);
                    this->exit_flag = true;
                }
                this->exit_cond.notify_all();
                this->prune_thread.join();
                this->reaper_started = false;
            }

            typename _bct::_bcom_t::iterator i;
            typename _bct::clean_func_type cleanup_func = bc_cleanup();

            for (i = this->_bc_map.begin(); i != this->_bc_map.end(); ++i)
                cleanup_func(i->second);
            this->_bc_map.clear();
        };
    virtual obj_type& operator[](key_type objid)
        {
            std::unique_lock lock(this->map_mutex);
            _bcos_t& item = this->_bc_map[objid];

            item.lastused = _bc_time::now();
            return item.obj;
        };
    size_t size(void)
        {
            std::unique_lock lock(this->map_mutex);
            return this->_bc_map.size();
        };
    void erase(key_type objid)
        {
            std::unique_lock lock(this->map_mutex);
            typename _bct::_bcom_t::iterator object = this->_bc_map.find(objid);

            if (object != this->_bc_map.end())
            {
                typename _bct::clean_func_type cleanup_func = bc_cleanup();

                cleanup_func(object->second);
                this->_bc_map.erase(object);
            }
        };
    void each(std::function<void(obj_type&)> func)
        {
            std::unique_lock lock(this->map_mutex);
            std::for_each(this->_bc_map.begin(),
                          this->_bc_map.end(),
                          [&] (typename _bct::_bcom_t::value_type& v)
                            { func(v.second.obj); });
        };
};

#endif /* __INC_CUDDLY_CACHE_H__ */
