/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#ifndef __PLURALS_MESSAGE_FORMATTER_H__
#define __PLURALS_MESSAGE_FORMATTER_H__
#include <core/cdroidefs.h>
#include <string>
#include <map>
namespace cdroid{
class Resources;

/** Port of android.util.PluralsMessageFormatter (@hide, android-36
 * PluralsMessageFormatter.java) — a thin helper over ICU MessageFormat syntax.
 * CDROID implements the subset the framework's a11y strings actually use:
 *   - '{name}' substitution
 *   - one plural group '{name, plural, =n{...} other{...}}' where '#' inside
 *     a branch stands for the plural number and nested '{other}' names keep
 *     substituting
 * Exact-match '=n' branches and 'other' cover every framework template
 * (rating_label et al.); CLDR keyword branches (zero/one/few/many) fall back
 * to 'other' until i18n grows rule selection. */
class CDROID_PUBLIC_API PluralsMessageFormatter{
public:
    static std::string format(Resources& res,
            const std::map<std::string,double>& arguments, int messageId);
};
}/*endof namespace*/
#endif
