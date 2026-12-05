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
#include <lifecycle/hasdefaultviewmodelproviderfactory.h>
#include <core/classloader.h>
#include <porting/cdlog.h>

namespace cdroid{
namespace lifecycle{
namespace {
/* androidx.lifecycle.DefaultViewModelProviderFactory is package-private
 * upstream; it stays internal here too. There is no reflection: creation goes
 * straight through the process-wide ClassLoader<ViewModel, CreationExtras&>
 * registry that REGISTER_VIEWMODEL fills. */
class DefaultViewModelProviderFactory : public ViewModelProvider::Factory {
public:
    ViewModel* create(const std::string& modelClass, CreationExtras& extras) override {
        ViewModel* viewModel = ClassLoader<ViewModel, CreationExtras&>::instance()
                .create(modelClass, extras).release();
        LOGW_IF(viewModel == nullptr,
                "DefaultViewModelProviderFactory: no ViewModel registered for %s "
                "(REGISTER_VIEWMODEL)", modelClass.c_str());
        return viewModel;
    }
};

DefaultViewModelProviderFactory& defaultViewModelProviderFactory() {
    static DefaultViewModelProviderFactory sDefault;
    return sDefault;
}
}  // namespace

ViewModelProvider::Factory& HasDefaultViewModelProviderFactory::getDefaultViewModelProviderFactory(){
    return defaultViewModelProviderFactory();
}

CreationExtras& HasDefaultViewModelProviderFactory::getDefaultViewModelCreationExtras(){
    return const_cast<CreationExtras&>(EmptyCreationExtras());
}

}//namespace lifecycle
}//namespace cdroid
