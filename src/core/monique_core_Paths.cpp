/*
** Monique is Free and Open Source Software
**
** Monique is made available under the Gnu General Public License, v3.0
** https://www.gnu.org/licenses/gpl-3.0.en.html; The authors of the code
** reserve the right to re-license their contributions under the MIT license in the
** future at the discretion of the project maintainers.
**
** Copyright 2016-2022 by various individuals as described by the git transaction log
**
** All source at: https://github.com/surge-synthesizer/monique-monosynth.git
**
** Monique was a commercial product from 2016-2021, with copyright and ownership
** in that period held by Thomas Arndt at Monoplugs. Thomas made Monique
** open source in December 2021.
*/

#include "monique_core_Paths.h"

#include <iostream>
#include <stdexcept>

#include <sst/plugininfra/paths.h>

namespace
{
constexpr const char *vendor_name = "Surge Synth Team";
constexpr const char *product_name = "Monique";

juce::File to_juce_file(const fs::path &path)
{
#if JUCE_WINDOWS
    return juce::File(juce::String((wchar_t *)path.u16string().c_str()));
#else
    return juce::File(juce::String::fromUTF8(path.u8string().c_str()));
#endif
}

juce::File no_home_folder(const char *why)
{
    static const juce::File folder = [why] {
        auto temp = to_juce_file(sst::plugininfra::paths::createTemporaryDirectory("Monique"));
        std::cerr << "Monique: " << why << ". Keeping user data in " << temp.getFullPathName()
                  << " until it is cleared." << std::endl;
        return temp;
    }();
    return folder;
}
} // namespace

bool (*monique_paths::move_to_trash)(const juce::File &) = [](const juce::File &file) {
    return file.moveToTrash();
};

juce::File monique_paths::user_folder()
{
    const auto override_folder =
        juce::SystemStats::getEnvironmentVariable("MONIQUE_DOCUMENT_FOLDER", {});
    if (juce::File::isAbsolutePath(override_folder))
    {
        return juce::File(override_folder).getChildFile(vendor_name).getChildFile(product_name);
    }

    try
    {
        return to_juce_file(
            sst::plugininfra::paths::bestDocumentsVendorFolderPathFor(vendor_name, product_name));
    }
    catch (const std::runtime_error &e)
    {
        return no_home_folder(e.what());
    }
}

juce::File monique_paths::factory_folder()
{
    using sst::plugininfra::paths::bestLibrarySharedVendorFolderPathFor;
    try
    {
        const auto local =
            to_juce_file(bestLibrarySharedVendorFolderPathFor(vendor_name, product_name, true));
        // a leftover folder must not hide a system wide install
        if (local.getChildFile("Patches").isDirectory())
        {
            return local;
        }
    }
    catch (const std::runtime_error &)
    {
        // no home, so only a system wide install is possible
    }

    try
    {
        return to_juce_file(bestLibrarySharedVendorFolderPathFor(vendor_name, product_name));
    }
    catch (const std::runtime_error &)
    {
        return user_folder().getChildFile("Factory");
    }
}

juce::File monique_paths::find_file(const juce::String &relative_path)
{
    const auto user_file = user_folder().getChildFile(relative_path);
    return user_file.existsAsFile() ? user_file : factory_folder().getChildFile(relative_path);
}

juce::StringArray monique_paths::list_names(const juce::String &relative_folder,
                                            const juce::String &extension)
{
    juce::StringArray names;
    const bool ignore_case = !juce::File::areFileNamesCaseSensitive();
    for (const auto &root : {user_folder(), factory_folder()})
    {
        for (const auto &file : root.getChildFile(relative_folder)
                                    .findChildFiles(juce::File::findFiles, false, "*" + extension))
        {
            names.addIfNotAlreadyThere(file.getFileNameWithoutExtension(), ignore_case);
        }
    }
    names.sortNatural();
    return names;
}
