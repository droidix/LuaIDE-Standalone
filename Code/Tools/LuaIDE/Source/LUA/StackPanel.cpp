/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include "StackPanel.hxx"
#include <QFileInfo>

namespace
{
    enum StackColumn { LineColumn, FunctionColumn, ScriptColumn, ColumnCount };
}

DHStackWidget::DHStackWidget(QWidget* parent)
    : QTableWidget(0, ColumnCount, parent)
{
    setMinimumWidth(320);
    setColumnWidth(LineColumn, 48);
    setColumnWidth(FunctionColumn, 144);
    setWordWrap(false);
    connect(this, SIGNAL(doubleClicked(const QModelIndex &)), this, SLOT(OnDoubleClicked(const QModelIndex &)));
    LUAStackTrackerMessages::Handler::BusConnect();
}
DHStackWidget::~DHStackWidget()
{
    LUAStackTrackerMessages::Handler::BusDisconnect();
    clearContents();
    setRowCount(0);
}

void DHStackWidget::DeleteAll()
{
    clearContents();
    setRowCount(0);
}

//////////////////////////////////////////////////////////////////////////
//Debugger Messages, from the LUAEditor::LUABreakpointTrackerMessages::Bus
void DHStackWidget::StackUpdate(const LUAEditor::StackList& stackList)
{
    DeleteAll();

    for (const auto& entry : stackList)
    {
        AppendStackEntry(entry);
    }
}

void DHStackWidget::StackClear()
{
    DeleteAll();
}

void DHStackWidget::AppendStackEntry(const LUAEditor::StackEntry& entry)
{
    const int row = rowCount();
    insertRow(row);
    auto setCell = [this, row](StackColumn column, const QString& text)
    {
        auto* cell = new QTableWidgetItem(text);
        cell->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        setItem(row, column, cell);
        return cell;
    };
    setCell(LineColumn, QString::number(entry.m_blobLine + 1));
    const QString function = QString::fromUtf8(entry.m_functionName.c_str());
    setCell(FunctionColumn, function)->setToolTip(function);

    const QString path = QString::fromUtf8(entry.m_blob.c_str());
    auto* script = setCell(ScriptColumn, QFileInfo(path).fileName());
    script->setData(Qt::UserRole, path);
    script->setToolTip(path);
}

// QT table view messages
void DHStackWidget::OnDoubleClicked(const QModelIndex& modelIdx)
{
    const int line = modelIdx.siblingAtColumn(LineColumn).data().toInt();
    const auto path = modelIdx.siblingAtColumn(ScriptColumn).data(Qt::UserRole).toString().toUtf8();
    LUAEditor::LUAStackRequestMessages::Bus::Broadcast(
        &LUAEditor::LUAStackRequestMessages::Bus::Events::RequestStackClicked,
        AZStd::string(path.constData()), line);
}
