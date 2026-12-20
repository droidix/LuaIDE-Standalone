/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/base.h>
#include <AzCore/std/string/string.h>
#include <AzToolsFramework/UI/LegacyFramework/Core/EditorContextBus.h>
#include <AzCore/PlatformIncl.h>

namespace LUAEditor
{
    struct DocumentInfo
    {
        AZStd::string m_assetId;
        AZStd::string m_scriptAsset;
        AZStd::string m_assetName;
        AZStd::string m_displayName;

        AZ::u64 m_lastKnownModTime = 0;
        bool m_bReadOnly = false;
        bool m_bDataIsLoaded = false;
        bool m_bDataIsWritten = true;
        bool m_bCloseAfterSave = false;
        bool m_bUntitledDocument = false;
        bool m_bIsModified = false;
        bool m_bIsBeingSaved = false;
        int m_PresetLineAtOpen = 1;
    };

    class ContextInterface
        : public LegacyFramework::EditorContextMessages
    {
    public:
        typedef AZ::EBus<ContextInterface> Bus;
        typedef Bus::Handler Handler;

        virtual void ShowLUAEditorView() = 0;
    };
}
