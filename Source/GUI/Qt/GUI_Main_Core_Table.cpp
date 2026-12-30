// BWF MetaEdit GUI - A GUI for BWF MetaEdit
//
// This code was created in 2010 for the Library of Congress and the
// other federal government agencies participating in the Federal Agencies
// Digital Guidelines Initiative and it is in the public domain.
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

//---------------------------------------------------------------------------
#include "GUI/Qt/GUI_Main_Core_Table.h"
#include "GUI/Qt/GUI_Main.h"
#include "GUI/Qt/GUI_Main_xxxx_Bext.h"
#include "GUI/Qt/GUI_Main_xxxx_CodingHistoryDialog.h"
#include "GUI/Qt/GUI_Main_xxxx_DateDialog.h"
#include "GUI/Qt/GUI_Main_xxxx_Loudness.h"
#include "GUI/Qt/GUI_Main_xxxx_TextEditDialog.h"
#include "GUI/Qt/GUI_Main_xxxx_TimeReferenceDialog.h"
#include "GUI/Qt/GUI_Main_xxxx_UmidDialog.h"
#include "Common/Core.h"
#include "ZenLib/ZtringListList.h"
#include <QLabel>
#include <QEvent>
#include <QFont>
#include <QTextEdit>
#include <QDateEdit>
#include <QSpinBox>
#include <QItemDelegate>
#include <QStandardItemModel>
#include <QDate>
#include <QContextMenuEvent>
#include <QItemSelectionModel>
#include <QAction>
#include <QMenu>
#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QCalendarWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPushButton>
#include <QShortcut>
#include <QStyle>
#include <QMetaProperty>
using namespace ZenLib;
using namespace std;
//---------------------------------------------------------------------------

//***************************************************************************
// Static objects
//***************************************************************************
int GUI_Main_Core_Table::SortColumn=FILENAME_COL;
Qt::SortOrder GUI_Main_Core_Table::SortOrder=Qt::AscendingOrder;

//***************************************************************************
// Helpers
//***************************************************************************

//---------------------------------------------------------------------------
// Content of all input widgets of a dialog, for detecting if the user changed something
static QVariantList Dialog_Content(const QDialog* Dialog)
{
    QVariantList Content;
    const QList<QWidget*> Widgets=Dialog->findChildren<QWidget*>();
    for (int Pos=0; Pos<Widgets.size(); Pos++)
    {
        if (QTextEdit* TextEdit=qobject_cast<QTextEdit*>(Widgets[Pos]))
            Content.append(TextEdit->toPlainText()); //User property is HTML, which depends on the style
        else if (QTableWidget* Table=qobject_cast<QTableWidget*>(Widgets[Pos]))
        {
            for (int Row=0; Row<Table->rowCount(); Row++)
                for (int Column=0; Column<Table->columnCount(); Column++)
                    Content.append(Table->item(Row, Column)?Table->item(Row, Column)->text():QString());
        }
        else
        {
            QMetaProperty Property=Widgets[Pos]->metaObject()->userProperty();
            if (Property.isValid())
                Content.append(Property.read(Widgets[Pos]));
        }
    }
    return Content;
}

//---------------------------------------------------------------------------
static bool IsTimeReference(const string &Field)
{
    return Field=="TimeReference" || Field=="TimeReference (translated)";
}

//***************************************************************************
// Constructor/Destructor
//***************************************************************************

//---------------------------------------------------------------------------
GUI_Main_Core_Table::GUI_Main_Core_Table(Core* _C, GUI_Main* parent)
: GUI_Main_xxxx__Common(_C, parent)
{
    MenuHandler=new GUI_Main_xxxx_EditMenu(parent, _C, this);
    connect(this, SIGNAL(itemSelectionChanged()), this, SLOT(onItemSelectionChanged()));
    connect(MenuHandler, SIGNAL(valuesChanged(bool)), this, SLOT(onValuesChanged(bool)));
}

GUI_Main_Core_Table::~GUI_Main_Core_Table()
{
    delete MenuHandler; //MenuHandler=NULL;
}

//***************************************************************************
// Events
//***************************************************************************

//---------------------------------------------------------------------------
void GUI_Main_Core_Table::contextMenuEvent (QContextMenuEvent* Event)
{
        QTableWidgetItem* Item=itemAt(Event->pos());
        if (Item)
           setCurrentItem(Item, QItemSelectionModel::Select);

    //force menu update before opening
    onItemSelectionChanged();

    MenuHandler->showContextMenu(Event->globalPos());
}

//---------------------------------------------------------------------------
 void GUI_Main_Core_Table::keyPressEvent(QKeyEvent* Event)
{
    if (selectedItems().size()==1)
    {
        QTableWidgetItem* Item=selectedItems().at(0);
        string FileName=FileName_Before+item(Item->row(), FILENAME_COL)->text().toUtf8().data();
        string Field=horizontalHeaderItem(Item->column())->text().toUtf8().data();

        if (Event->matches(QKeySequence::Copy))
        {
            QApplication::clipboard()->setText(QString::fromUtf8(C->Get(FileName, Field).c_str()));

            Event->accept();
            return;
        }
        else if (Event->matches(QKeySequence::Paste))
        {
            if (!QApplication::clipboard()->text().isEmpty() && C->IsValid(FileName, Field, QApplication::clipboard()->text().toStdString()))
            {
                string NewValue=QApplication::clipboard()->text().toStdString();
                AdaptEOL(NewValue, adapt_n);

                item(Item->row(), Item->column())->setText(QString::fromUtf8(NewValue.c_str()));
                dataChanged(indexFromItem(item(Item->row(), Item->column())), indexFromItem(item(Item->row(), Item->column())));

                update(indexFromItem(item(Item->row(), Item->column())));

                //Special case
                if (Field=="TimeReference")
                    SetText(*Item, "TimeReference (translated)");
                if (Field=="TimeReference (translated)")
                    SetText(*Item, "TimeReference");
                if (Field=="OriginationDate")
                    SetText(*Item, "OriginationTime");
                if (Field=="OriginationTime")
                    SetText(*Item, "OriginationDate");

                //Changing BextVersion Enabled value
                SetText   (*Item, "BextVersion");
                SetEnabled(*Item, "BextVersion");

                Event->accept();
                return;
            }
        }
    }

    QTableWidget::keyPressEvent(Event);
}

//---------------------------------------------------------------------------
bool GUI_Main_Core_Table::edit (const QModelIndex &index, EditTrigger trigger, QEvent *Event)
{
    bool ToReturn=Edit_Cell(index, trigger, Event);

    //User requested to go to another field from the dialog
    while (Edit_Next.isValid())
    {
        QPersistentModelIndex Current=Edit_Next;
        Edit_Next=QPersistentModelIndex();
        setCurrentIndex(Current);
        scrollTo(Current);
        Edit_Cell(Current, DoubleClicked, NULL);
    }
    Edit_Geometry.clear();

    return ToReturn;
}

//---------------------------------------------------------------------------
// index is persistent because rows may be sorted again when the content of a cell is modified
bool GUI_Main_Core_Table::Edit_Cell (const QPersistentModelIndex &index, EditTrigger trigger, QEvent *Event)
{
    //Must we edit or not
    if (!index.isValid())
        return QTableWidget::edit(index, trigger, Event); //Normal editing

    //Init
    string FileName=FileName_Before+item(index.row(), FILENAME_COL)->text().toUtf8().data();
    string Field=horizontalHeaderItem(index.column())->text().toUtf8().data();

    if (!Fill_Enabled(FileName, Field, C->Get(FileName, Field)))
        return false;

    //Line is selected?
    if (trigger==CurrentChanged)
    {
        C->Menu_File_Close_File_FileName_Clear();
        C->Menu_File_Close_File_FileName_Set(FileName_Before+item(index.row(), FILENAME_COL)->text().toUtf8().data());
        Main->Menu_Update();
    }

    //Should we handle edition manualy?
    if (trigger!=DoubleClicked && trigger!=AnyKeyPressed)
        return QTableWidget::edit(index, trigger, Event); //Normal editing

    //Retrieving data
    QString ModifiedContentQ;
    if (trigger==AnyKeyPressed)
    {
        ModifiedContentQ=((QKeyEvent*)Event)->text(); //What the user has pressed
        if (!ModifiedContentQ.isEmpty() && ModifiedContentQ[0]==(char)127)
            ModifiedContentQ.clear();
    }
    else
        ModifiedContentQ=index.model()->data(index.model()->index(index.row(), index.column(), rootIndex())).toString(); //Old value

    //Description / Originator / OriginatorReference
    if (Field=="Description" || Field=="Originator" || Field=="OriginatorReference" || Field=="IARL" || Field=="IART" || Field=="ICMS" || Field=="ICMT" || Field=="ICOP" || Field=="IENG" || Field=="IGNR" || Field=="IKEY" || Field=="IMED" || Field=="INAM" || Field=="IPRD" || Field=="ISBJ" || Field=="ISFT" || Field=="ISRC" || Field=="ISRF" || Field=="ITCH") //Most INFO fields added in order to permit to show warning
    {
        //User interaction
        GUI_Main_xxxx_TextEditDialog* Edit=new GUI_Main_xxxx_TextEditDialog(C, FileName, Field, ModifiedContentQ);
        if (!Edit_Exec(Edit, index, trigger==AnyKeyPressed))
        {
            delete Edit; //Edit=NULL;
            return false; //No change
        }
        delete Edit; //Edit=NULL;

        //Filling
        string NewValue=C->Get(FileName, Field);
        AdaptEOL(NewValue, adapt_n);
        item(index.row(), index.column())->setText(QString::fromUtf8(NewValue.c_str()));
        if (Field=="Originator")
            SetText(index, "IARL"); //IARL is sometimes updated if Originator is modified

        //Changing BextVersion Enabled value
        SetText   (index, "BextVersion");
        SetEnabled(index, "BextVersion");

        return false;
    }

    //Description / Originator / OriginatorReference
    if (Field=="UMID")
    {
        //User interaction
        GUI_Main_xxxx_UmidDialog* Edit=new GUI_Main_xxxx_UmidDialog(C, FileName, Field, ModifiedContentQ, this);
        if (!Edit_Exec(Edit, index, false))
        {
            delete Edit; //Edit=NULL;
            return false; //No change
        }
        delete Edit; //Edit=NULL;

        //Filling
        string NewValue=C->Get(FileName, Field);
        AdaptEOL(NewValue, adapt_n);
        item(index.row(), index.column())->setText(QString::fromUtf8(NewValue.c_str()));

        //Changing BextVersion Enabled value
        SetText   (index, "BextVersion");
        SetEnabled(index, "BextVersion");

        return false;
    }

    //BextVersion
    if (Field=="BextVersion")
    {
        if (Main->Bext_Toggle_Get())
        {
            //Retrieving data
            int8u NewValue=Ztring().From_UTF8(C->Get(FileName, "BextVersion").c_str()).To_int8u();
            if (NewValue>=Main->Bext_MaxVersion_Get())
            {
                bool HasV1=C->Get(FileName, "LoudnessValue").empty() && C->Get(FileName, "LoudnessRange").empty() && C->Get(FileName, "MaxTruePeakLevel").empty() && C->Get(FileName, "MaxMomentaryLoudness").empty() && C->Get(FileName, "MaxShortTermLoudness").empty();
                bool HasV0=HasV1 && C->Get(FileName, "UMID").empty();
                if (HasV0)
                    NewValue=0;
                else if (HasV1)
                    NewValue=1;
                else
                    NewValue=2;
            }
            else
                NewValue++;

            //Filling
            C->Set(FileName, "BextVersion", Ztring::ToZtring(NewValue).To_UTF8());
            item(index.row(), index.column())->setText(Ztring::ToZtring(NewValue).To_UTF8().c_str());
            Colors_Update(item(index.row(), index.column()), FileName, Field); //Must be forced because normal method does not handle Yes/No
            return false;
        }
        else
        {
            //User interaction
            GUI_Main_xxxx_Bext* Edit=new GUI_Main_xxxx_Bext(C, FileName, Main->Bext_MaxVersion_Get());
            if (!Edit_Exec(Edit, index, false))
            {
                delete Edit; //Edit=NULL;
                return false; //No change
            }
            delete Edit; //Edit=NULL;
            Ztring NewValue=Ztring().From_UTF8(C->Get(FileName, "BextVersion"));

            //Updating
            item(index.row(), index.column())->setText(NewValue.To_UTF8().c_str());
            Colors_Update(item(index.row(), index.column()), FileName, Field); //Must be forced because normal method does not handle Yes/No
            return false;
        }
    }

    //OriginationDate / OriginationTime / ICRD
    if (Field=="OriginationDate" || Field=="OriginationTime" || Field=="ICRD" || Field=="IDIT")
    {
        //User interaction
        GUI_Main_xxxx_DateDialog* Edit=new GUI_Main_xxxx_DateDialog(C, FileName, Field, ModifiedContentQ);
        if (!Edit_Exec(Edit, index, trigger==AnyKeyPressed))
        {
            delete Edit; //Edit=NULL;
            return false; //No change
        }
        delete Edit; //Edit=NULL;

        //Updating
        string NewValue=C->Get(FileName, Field);
        AdaptEOL(NewValue, adapt_n);
        item(index.row(), index.column())->setText(QString::fromUtf8(NewValue.c_str()));

        //Changing BextVersion Enabled value
        SetText   (index, "BextVersion");
        SetEnabled(index, "BextVersion");

        return false;
    }

    //TimeReference
    if (Field=="TimeReference (translated)" || Field=="TimeReference")
    {
        //User interaction
        GUI_Main_xxxx_TimeReferenceDialog* Edit=new GUI_Main_xxxx_TimeReferenceDialog(C, FileName, "TimeReference");
        if (!Edit_Exec(Edit, index, false))
        {
            delete Edit; //Edit=NULL;
            return false; //No change
        }
        delete Edit; //Edit=NULL;

        //Updating
        SetText(index, "TimeReference");
        SetText(index, "TimeReference (translated)");

        //Changing BextVersion Enabled value
        SetText   (index, "BextVersion");
        SetEnabled(index, "BextVersion");

        return false;
    }

    //History
    if (Field=="CodingHistory")
    {
        //User interaction
        GUI_Main_xxxx_CodingHistoryDialog* Edit=new GUI_Main_xxxx_CodingHistoryDialog(C, FileName, Field, ModifiedContentQ, C->Rules);
        if (!Edit_Exec(Edit, index, trigger==AnyKeyPressed))
        {
            delete Edit; //Edit=NULL;
            return false; //No change
        }
        if (!C->IsValid(FileName, Field, Edit->Value().toUtf8().data()))
            Edit_Next=QPersistentModelIndex(); //Content was refused, staying on this field
        delete Edit; //Edit=NULL;

        //Updating
        string NewValue=C->Get(FileName, Field);
        AdaptEOL(NewValue, adapt_n);
        item(index.row(), index.column())->setText(QString::fromUtf8(NewValue.c_str()));

        //Changing BextVersion Enabled value
        SetText   (index, "BextVersion");
        SetEnabled(index, "BextVersion");

        return false;
    }

    //f
    if (Field=="LoudnessValue" || Field=="LoudnessRange" || Field=="MaxTruePeakLevel" || Field=="MaxMomentaryLoudness" || Field=="MaxShortTermLoudness")
    {
        //User interaction
        GUI_Main_xxxx_Loudness* Edit=new GUI_Main_xxxx_Loudness(C, FileName, Field, ModifiedContentQ, C->Rules.Tech3285_Req);
        if (!Edit_Exec(Edit, index, false))
        {
            delete Edit; //Edit=NULL;
            return false; //No change
        }
        delete Edit; //Edit=NULL;

        //Updating
        string NewValue=C->Get(FileName, Field);
        AdaptEOL(NewValue, adapt_n);
        item(index.row(), index.column())->setText(QString::fromUtf8(NewValue.c_str()));

        //Changing BextVersion Enabled value
        SetText   (index, "BextVersion");
        SetEnabled(index, "BextVersion");

        return false;
    }

    return QTableWidget::edit(index, trigger, Event); //Normal editing
}

//---------------------------------------------------------------------------
QModelIndex GUI_Main_Core_Table::Edit_Neighbor (const QModelIndex &Index, int RowStep, int ColumnStep)
{
    string Field_Current=horizontalHeaderItem(Index.column())->text().toUtf8().data();

    for (int Row=Index.row()+RowStep, Column=Index.column()+ColumnStep; Row>=0 && Row<rowCount() && Column>FILENAME_COL && Column<columnCount(); Row+=RowStep, Column+=ColumnStep)
    {
        string FileName=FileName_Before+item(Row, FILENAME_COL)->text().toUtf8().data();
        string Field=horizontalHeaderItem(Column)->text().toUtf8().data();

        if (!C->IsValid_Get(FileName) || C->IsReadOnly_Get(FileName) || (C->C2PA_Reject && C->Get(FileName, "C2PA")!="No"))
            continue; //File is not editable
        if (!Fill_Enabled(FileName, Field, C->Get(FileName, Field)))
            continue; //Field is not editable
        if (Field=="BextVersion" && Main->Bext_Toggle_Get())
            continue; //No dialog, the value would be directly changed
        if (ColumnStep && IsTimeReference(Field) && IsTimeReference(Field_Current))
            continue; //Same dialog

        return model()->index(Row, Column);
    }

    return QModelIndex();
}

//---------------------------------------------------------------------------
bool GUI_Main_Core_Table::Edit_Exec (QDialog* Edit, const QModelIndex &Index, bool Modified)
{
    static const struct
    {
        const char*             Text;
        const char*             ToolTip;
        QStyle::StandardPixmap  Icon;
        int                     Key;
        int                     RowStep;
        int                     ColumnStep;
    }
    Directions[]=
    {
        {"Previous file" , "Save changes and edit the same field of the previous file"   , QStyle::SP_ArrowUp   , Qt::Key_Up   , -1,  0},
        {"Next file"     , "Save changes and edit the same field of the next file"       , QStyle::SP_ArrowDown , Qt::Key_Down ,  1,  0},
        {"Previous field", "Save changes and edit the previous field of the same file"   , QStyle::SP_ArrowLeft , Qt::Key_Left ,  0, -1},
        {"Next field"    , "Save changes and edit the next field of the same file"       , QStyle::SP_ArrowRight, Qt::Key_Right,  0,  1},
    };
    #if defined(__APPLE__)
        static const int Modifiers=Qt::CTRL|Qt::ALT; //Option+arrow is for moving in the text
    #else
        static const int Modifiers=Qt::ALT;
    #endif

    //The user must know which file is edited
    Edit->setWindowTitle(Edit->windowTitle()+" - "+item(Index.row(), FILENAME_COL)->text());

    //Navigation buttons, above the dialog buttons
    QDialogButtonBox* Buttons=Edit->findChild<QDialogButtonBox*>();
    QVariantList Content;
    if (Buttons && Edit->layout())
    {
        QWidget* Bottom=new QWidget(Edit);
        delete Edit->layout()->replaceWidget(Buttons, Bottom);
        QHBoxLayout* Navigation=new QHBoxLayout();
        QVBoxLayout* L=new QVBoxLayout(Bottom);
        L->setContentsMargins(0, 0, 0, 0);
        L->addLayout(Navigation);
        L->addWidget(Buttons);

        //Explicit actions are considered as a modification even if the displayed content is same (e.g. a default value is displayed but the field is empty)
        const QList<QAbstractButton*> Actions=Buttons->buttons();
        for (int Pos=0; Pos<Actions.size(); Pos++)
            connect(Actions[Pos], &QAbstractButton::clicked, Edit, [&Modified]() {Modified=true;});
        if (QCalendarWidget* Calendar=Edit->findChild<QCalendarWidget*>())
            connect(Calendar, &QCalendarWidget::clicked, Edit, [&Modified]() {Modified=true;});

        for (size_t Pos=0; Pos<sizeof(Directions)/sizeof(*Directions); Pos++)
        {
            QKeySequence Key(Modifiers|Directions[Pos].Key);
            QPushButton* Button=new QPushButton(style()->standardIcon(Directions[Pos].Icon), tr(Directions[Pos].Text));
            Button->setToolTip(tr(Directions[Pos].ToolTip)+" ("+Key.toString(QKeySequence::NativeText)+")");
            Button->setAutoDefault(false);
            Navigation->addWidget(Button);

            QPersistentModelIndex Next=Edit_Neighbor(Index, Directions[Pos].RowStep, Directions[Pos].ColumnStep);
            if (!Next.isValid())
            {
                Button->setEnabled(false);
                continue;
            }

            bool SameField=Directions[Pos].RowStep;
            auto Navigate=[this, Edit, Buttons, Button, Next, SameField, &Modified, &Content]()
            {
                //Moving the focus commits the content being edited (e.g. a table cell)
                QWidget* Focus=Edit->focusWidget();
                Button->setFocus();

                Edit_Next=Next;
                Edit_Geometry=SameField?Edit->saveGeometry():QByteArray();
                if (!Modified && Dialog_Content(Edit)==Content)
                {
                    Edit->reject(); //Nothing to save, and some dialogs show a default value which must not be saved if the user only passes by
                    return;
                }

                Buttons->accepted(); //Same as OK, including the display of an error message if the value is not valid
                if (Edit->result()!=QDialog::Accepted)
                {
                    Edit_Next=QPersistentModelIndex();
                    if (Focus)
                        Focus->setFocus();
                }
            };
            connect(Button, &QPushButton::clicked, Edit, Navigate);
            QShortcut* Shortcut=new QShortcut(Key, Edit);
            Shortcut->setAutoRepeat(false);
            connect(Shortcut, &QShortcut::activated, Edit, Navigate);
        }

        Content=Dialog_Content(Edit);
    }

    //Same place as the previous dialog
    if (!Edit_Geometry.isEmpty())
        Edit->restoreGeometry(Edit_Geometry);

    return Edit->exec()==QDialog::Accepted;
}

//---------------------------------------------------------------------------
void GUI_Main_Core_Table::onItemSelectionChanged()
{
    //Retrieving data
    QList<QTableWidgetItem*> SelectedItems=selectedItems();
    QList<QPair<string, string> > Items;
    for (int Pos=0; Pos<SelectedItems.size(); Pos++)
    {
        QTableWidgetItem* Item=SelectedItems.at(Pos);
        string FileName=FileName_Before+item(Item->row(), FILENAME_COL)->text().toUtf8().data();
        string Field=horizontalHeaderItem(Item->column())->text().toUtf8().data();
        Items.append(qMakePair(FileName, Field));
    }

    MenuHandler->updateEditMenu(Items);
}

//---------------------------------------------------------------------------
void GUI_Main_Core_Table::onValuesChanged(bool onlySelected)
{
    //Retrieving data
    QList<QTableWidgetItem*> SelectedItems=selectedItems();

    if (onlySelected)
    {
        for (int Pos=0; Pos<SelectedItems.size(); Pos++)
        {
            QTableWidgetItem* Item=SelectedItems.at(Pos);
            string FileName=FileName_Before+item(Item->row(), FILENAME_COL)->text().toUtf8().data();
            string Field=horizontalHeaderItem(Item->column())->text().toUtf8().data();

            //Updating
            string NewValue=C->Get(FileName, Field);
            AdaptEOL(NewValue, adapt_n);
            item(Item->row(), Item->column())->setText(QString::fromUtf8(NewValue.c_str()));
            dataChanged(indexFromItem(item(Item->row(), Item->column())), indexFromItem(item(Item->row(), Item->column())));

            //Special case
            if (Field=="TimeReference")
                SetText(*Item, "TimeReference (translated)");
            if (Field=="TimeReference (translated)")
                SetText(*Item, "TimeReference");
            if (Field=="OriginationDate")
                SetText(*Item, "OriginationTime");
            if (Field=="OriginationTime")
                SetText(*Item, "OriginationDate");

            //Changing BextVersion Enabled value
            SetText   (*Item, "BextVersion");
            SetEnabled(*Item, "BextVersion");
        }
    }
    else
    {
        for (int Pos=0; Pos<SelectedItems.size(); Pos++)
        {
            QTableWidgetItem* Item=SelectedItems.at(Pos);
            string FileName=FileName_Before+item(Item->row(), FILENAME_COL)->text().toUtf8().data();
            string Field=horizontalHeaderItem(Item->column())->text().toUtf8().data();

            for (int Row=0; Row<rowCount(); Row++)
            {
                string FileName=FileName_Before+item(Row, FILENAME_COL)->text().toUtf8().data();
                string NewValue=C->Get(FileName, Field);
                AdaptEOL(NewValue, adapt_n);
                item(Row, Item->column())->setText(QString::fromUtf8(NewValue.c_str()));
                dataChanged(indexFromItem(item(Row, Item->column())), indexFromItem(item(Row, Item->column())));

                //Special case
                if (Field=="TimeReference")
                    SetText(*item(Row, Item->column()), "TimeReference (translated)");
                if (Field=="TimeReference (translated)")
                    SetText(*item(Row, Item->column()), "TimeReference");
                if (Field=="OriginationDate")
                    SetText(*item(Row, Item->column()), "OriginationTime");
                if (Field=="OriginationTime")
                SetText(*item(Row, Item->column()), "OriginationDate");

                //Changing BextVersion Enabled value
                SetText   (*item(Row, Item->column()), "BextVersion");
                SetEnabled(*item(Row, Item->column()), "BextVersion");
            }
        }
    }

    //Menu
    Main->Menu_Update();

    viewport()->update();
}

//***************************************************************************
// Helpers
//***************************************************************************

//---------------------------------------------------------------------------
const string &GUI_Main_Core_Table::Fill_Content ()
{
    return C->Core_Get();
}

//---------------------------------------------------------------------------
group GUI_Main_Core_Table::Fill_Group ()
{
    return Group_Core;
}

//---------------------------------------------------------------------------
bool GUI_Main_Core_Table::Fill_Enabled (const string &FileName, const string &Field, const string &Value)
{
    if (Field=="FileName")
        return false;

    if (Field=="BextVersion")
    {
        if (Main->Bext_MaxVersion_Get()>2 || Ztring().From_UTF8(C->Get(FileName, "BextVersion")).To_int16u()>Main->Bext_MaxVersion_Get() || (C->Get(FileName, "LoudnessValue").empty() && C->Get(FileName, "LoudnessRange").empty() && C->Get(FileName, "MaxTruePeakLevel").empty() && C->Get(FileName, "MaxMomentaryLoudness").empty() && C->Get(FileName, "MaxShortTermLoudness").empty()))
            return true;
        else
            return false;
    }

    if (!C->Overwrite_Reject)
        return true;

    return Value.empty();
}
