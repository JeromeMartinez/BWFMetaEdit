// BWF MetaEdit GUI - A GUI for BWF MetaEdit
//
// This code was created in 2010 for the Library of Congress and the
// other federal government agencies participating in the Federal Agencies
// Digital Guidelines Initiative and it is in the public domain.
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

//---------------------------------------------------------------------------
#include "GUI/Qt/GUI_Main_xxxx_C2PADialog.h"
#include "GUI/Qt/GUI_Colors.h"
#include "Common/Core.h"
#include "Riff/Riff_C2PA_Helpers.h"
#include "ZenLib/Ztring.h"
#include "ZenLib/File.h"
#include "ThirdParty/json/json.h"
#include <QLabel>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QScrollArea>
#include <QFrame>
#include <QHeaderView>
#include <QTableWidget>
#include <QTabWidget>
#include <QTextEdit>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QApplication>
#include <QScreen>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QRegularExpression>
#include <algorithm>
#include <cstdlib>
using namespace ZenLib;
using namespace std;
//---------------------------------------------------------------------------

//***************************************************************************
// JSON helpers
//***************************************************************************

//---------------------------------------------------------------------------
static json_value_s* Json_Object_Find(json_value_s* Value, const string &Key)
{
    if (!Value || Value->type!=json_type_object)
        return NULL;

    json_object_s* Object=json_value_as_object(Value);
    if (!Object)
        return NULL;

    for (json_object_element_s* Element=Object->start; Element; Element=Element->next)
        if (Element->name && Element->name->string && Key==Element->name->string)
            return Element->value;

    return NULL;
}

//---------------------------------------------------------------------------
static QString Json_String(json_value_s* Value)
{
    if (!Value)
        return QString();

    if (Value->type==json_type_string)
    {
        json_string_s* String=json_value_as_string(Value);
        if (String && String->string)
            return QString::fromUtf8(String->string, (int)String->string_size);
    }
    else if (Value->type==json_type_number)
    {
        json_number_s* Number=json_value_as_number(Value);
        if (Number && Number->number)
            return QString::fromUtf8(Number->number, (int)Number->number_size);
    }
    else if (Value->type==json_type_true)
        return "true";
    else if (Value->type==json_type_false)
        return "false";

    return QString();
}

//---------------------------------------------------------------------------
static QList<json_value_s*> Json_Members (json_value_s* Value)
{
    QList<json_value_s*> ToReturn;

    if (!Value)
        return ToReturn;

    if (Value->type==json_type_array)
    {
        json_array_s* Array=json_value_as_array(Value);
        if (Array)
            for (json_array_element_s* Element=Array->start; Element; Element=Element->next)
                ToReturn.append(Element->value);
    }
    else if (Value->type==json_type_object)
    {
        json_object_s* Object=json_value_as_object(Value);
        if (Object)
            for (json_object_element_s* Element=Object->start; Element; Element=Element->next)
                ToReturn.append(Element->value);
    }

    return ToReturn;
}

//---------------------------------------------------------------------------
static QString Json_CommonName (json_value_s* Value)
{
    QString CommonName=Json_String(Json_Object_Find(Value, "CN"));
    if (!CommonName.isEmpty())
        return CommonName;

    return Json_String(Json_Object_Find(Value, "O"));
}

//***************************************************************************
// Content helpers
//***************************************************************************

//---------------------------------------------------------------------------
//Text from a file, never handled as HTML
static QLabel* Value_Label (const QString &Value)
{
    QLabel* Label=new QLabel(Value);
    Label->setTextFormat(Qt::PlainText);
    Label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return Label;
}

//---------------------------------------------------------------------------
static QString History_Value (const vector<string> &Item, const char* Name)
{
    static const vector<string> Names=C2PA_History_Names();
    return QString::fromUtf8(Item[std::find(Names.begin(), Names.end(), Name)-Names.begin()].c_str());
}

//***************************************************************************
// Constructor/Destructor
//***************************************************************************

//---------------------------------------------------------------------------
GUI_Main_xxxx_C2PADialog::GUI_Main_xxxx_C2PADialog(Core* _C, const std::string &FileName_, QWidget* parent, bool Writable_)
: QDialog(parent)
{
    //Internal
    C=_C;
    FileName=FileName_;
    Status=C->Get(FileName, "C2PA");
    Manifest=C->Get(FileName, "c2pajson");
    ExternalName=C->Get(FileName, "C2PAFile");
    Writable=Writable_;
    //SignManifestPath is only known for the lifetime of the dialog instance that just imported a file (set in
    //OnMenu_Import); reopening the dialog on an already-staged file still detects the staged state (via
    //Update_PendingBanner querying Core directly) but can no longer show the original file name

    //Configuration
    setWindowFlags(windowFlags()&(~Qt::WindowContextHelpButtonHint));
    setWindowTitle("C2PA Content Credentials");
    setWindowIcon (QIcon(":/Image/Logo/Logo.png"));

    //Buttons
    Export=new QPushButton("&Export manifest...");
    Import=new QPushButton("&Import signing manifest...");
    Create=new QPushButton("C&reate signing manifest...");
    ClearImport=new QPushButton("&Clear staged manifest");
    Dialog=new QDialogButtonBox(QDialogButtonBox::Close);
    if (!Manifest.empty())
        Dialog->addButton(Export, QDialogButtonBox::ResetRole);
    if (Writable)
    {
        Dialog->addButton(Create, QDialogButtonBox::ActionRole);
        Dialog->addButton(Import, QDialogButtonBox::ActionRole);
        QString Tip;
        if (C->C2PA_SignCertificate.empty() || (C->C2PA_SignPrivateKey.empty() && C->C2PA_SignCommand.empty()))
            Tip=tr("Configure a signing certificate and private key (or signing command) in Preferences → C2PA first.");
        else if (Storage_Get(C, FileName)==Storage_None)
            Tip=tr("The manifest in this file can not be replaced, because the file is read only or is a RF64 or BW64 file.");
        Create->setEnabled(Tip.isEmpty());
        Import->setEnabled(Tip.isEmpty());
        Create->setToolTip(Tip);
        Import->setToolTip(Tip);
        Dialog->addButton(ClearImport, QDialogButtonBox::ActionRole);
    }
    connect(Dialog, SIGNAL(rejected()), this, SLOT(reject()));
    connect(Export, SIGNAL(clicked()), this, SLOT(OnMenu_Export()));
    connect(Import, SIGNAL(clicked()), this, SLOT(OnMenu_Import()));
    connect(Create, SIGNAL(clicked()), this, SLOT(OnMenu_Create()));
    connect(ClearImport, SIGNAL(clicked()), this, SLOT(OnMenu_ClearImport()));

    //Central - Summary
    QScrollArea* Scroll=new QScrollArea(this);
    Scroll->setWidgetResizable(true);
    Scroll->setFrameShape(QFrame::NoFrame);
    Scroll->setWidget(Build_Summary());
    Update_PendingBanner();

    //Central - Raw JSON
    QTextEdit* RawText=new QTextEdit(this);
    RawText->setReadOnly(true);
    static const int MaxSize=0x100000;
    if (Manifest.empty())
        RawText->setPlainText(Status=="No"?tr("No C2PA manifest present in this file."):tr("A C2PA manifest is present, but it could not be read."));
    else if (Manifest.size()<MaxSize)
        RawText->setPlainText(QString::fromUtf8(Manifest.c_str()));
    else
        RawText->setPlainText(QString::fromUtf8(Manifest.substr(0, MaxSize).c_str())+"\n...");

    Central=new QTabWidget(this);
    Central->addTab(Scroll,  tr("&Summary"));
    if (!Manifest.empty())
        Central->addTab(Build_History(), tr("&History"));
    Central->addTab(RawText, tr("&Raw JSON"));

    QVBoxLayout* L=new QVBoxLayout();
    L->addWidget(Central);
    L->addWidget(Dialog);

    setLayout(L);

    QScreen* Screen=QApplication::screenAt(mapToGlobal(QPoint(0,0)));
    if (Screen)
        resize(Screen->availableGeometry().width()/2, Screen->availableGeometry().height()/2);
}

//***************************************************************************
// Menu actions
//***************************************************************************

//---------------------------------------------------------------------------
void GUI_Main_xxxx_C2PADialog::OnMenu_Export ()
{
    //User interaction
    QString FileNamesQ=QFileDialog::getSaveFileName(this, tr("Export C2PA manifest..."), QString::fromUtf8(C->OpenSaveFolder.c_str()), "JSON files (*.json);;All files (*.*)");

    if (FileNamesQ.isEmpty())
        return;

    File F;
    if (!F.Create(ZenLib::Ztring().From_UTF8(FileNamesQ.toUtf8().data())))
        return;

    F.Write((const int8u*)Manifest.c_str(), Manifest.size());
}

//---------------------------------------------------------------------------
void GUI_Main_xxxx_C2PADialog::OnMenu_Import ()
{
    //User interaction
    QString FileNameQ=QFileDialog::getOpenFileName(this, tr("Import C2PA signing manifest..."), QString::fromUtf8(C->OpenSaveFolder.c_str()), "JSON files (*.json);;All files (*.*)");

    if (FileNameQ.isEmpty())
        return;

    //The manifest is staged as text (read now), not as a path: the file may not be reachable anymore by the
    //time Save() actually signs (portal-style file access on Flatpak, macOS sandboxed bookmarks...)
    File F;
    string Content;
    bool Ok=F.Open(ZenLib::Ztring().From_UTF8(FileNameQ.toUtf8().data()));
    if (Ok)
    {
        int64u F_Size=F.Size_Get();
        if (F_Size && F_Size<=((size_t)-1)-1)
        {
            int8u* Buffer=new int8u[(size_t)F_Size];
            size_t Buffer_Offset=0;
            while (Buffer_Offset<F_Size)
            {
                size_t BytesRead=F.Read(Buffer+Buffer_Offset, (size_t)F_Size-Buffer_Offset);
                if (BytesRead==0)
                    break;
                Buffer_Offset+=BytesRead;
            }
            Ok=Buffer_Offset==F_Size;
            if (Ok)
                Content.assign((const char*)Buffer, Buffer_Offset);
            delete[] Buffer;
        }
        else
            Ok=false;
    }

    if (!Ok)
    {
        QMessageBox::warning(this, tr("Import C2PA signing manifest..."), tr("Unable to read the selected manifest file."));
        return;
    }

    storage Storage=Storage_Get(C, FileName);
    Stage(C, FileName, Content, Storage==Storage_External || Storage==Storage_ExternalOnly);
    SignManifestPath=FileNameQ.toStdString();
    Update_PendingBanner();
}

//---------------------------------------------------------------------------
void GUI_Main_xxxx_C2PADialog::OnMenu_Create ()
{
    QString Title=QFileInfo(QString::fromUtf8(FileName.c_str())).fileName();
    storage Storage=Storage_Get(C, FileName);
    string SignManifest_New, SignManifest_KeepHistory, SignParent;
    if (!Create_Form(this, &Title, 1, Status=="No"?0:1, !C->C2PA_SignTA_URL.empty(), Storage, SignManifest_New, SignManifest_KeepHistory, &SignParent))
        return;

    bool IsExternal=Storage==Storage_External || Storage==Storage_ExternalOnly;
    if (SignManifest_KeepHistory.empty())
        Stage(C, FileName, SignManifest_New, IsExternal, SignParent);
    else
        Stage(C, FileName, SignManifest_KeepHistory, IsExternal);
    SignManifestPath.clear();
    Update_PendingBanner();
}

//---------------------------------------------------------------------------
GUI_Main_xxxx_C2PADialog::storage GUI_Main_xxxx_C2PADialog::Storage_Get (Core* C, const string &FileName)
{
    bool IsRequired=C->Get(FileName, "C2PASignSidecar")=="Required";
    if (!C->Get(FileName, "C2PAFile").empty())
        return IsRequired?Storage_ExternalOnly:Storage_External;
    if (C->Get(FileName, "C2PA")!="No")
        return IsRequired?Storage_None:Storage_FileOnly;
    return IsRequired?Storage_ExternalOnly:Storage_File;
}

//---------------------------------------------------------------------------
void GUI_Main_xxxx_C2PADialog::Stage (Core* C, const string &FileName, const string &SignManifest, bool IsExternal, const string &SignParent)
{
    C->Set(FileName, "C2PASignParent", SignParent);
    C->Set(FileName, "C2PASignSidecar", IsExternal?"Yes":string());
    C->Set(FileName, "C2PASignManifest", SignManifest);
}

//---------------------------------------------------------------------------
int GUI_Main_xxxx_C2PADialog::Create_ForAllFiles (Core* C, QWidget* parent)
{
    //Files which can be signed
    vector<string> FileNames=C->FileNames_Get();
    vector<string> Files_New, Files_Signed;
    size_t Counts[Storage_None]={};
    for (size_t Pos=0; Pos<FileNames.size(); Pos++)
    {
        if (!C->IsValid_Get(FileNames[Pos]))
            continue;
        storage Storage=Storage_Get(C, FileNames[Pos]);
        bool IsSigned=C->Get(FileNames[Pos], "C2PA")!="No";
        if (Storage==Storage_None || (IsSigned && C->C2PA_Reject))
            continue;
        Counts[Storage]++;
        (IsSigned?Files_Signed:Files_New).push_back(FileNames[Pos]);
    }
    size_t Count=Files_New.size()+Files_Signed.size();
    if (!Count)
    {
        QMessageBox::information(parent, tr("Sign all open files"), tr("There is no open file which can be signed."));
        return 0;
    }

    //The storage can be chosen if there is at least one file for which it can be chosen
    storage Storage=Storage_File;
    if (Counts[Storage_File]+Counts[Storage_External]==0)
        Storage=Counts[Storage_ExternalOnly]?Storage_ExternalOnly:Storage_FileOnly;
    else if (Counts[Storage_File]==0)
        Storage=Storage_External;

    string SignManifest_New, SignManifest_KeepHistory;
    if (!Create_Form(parent, NULL, Count, Files_Signed.size(), !C->C2PA_SignTA_URL.empty(), Storage, SignManifest_New, SignManifest_KeepHistory))
        return 0;
    if (SignManifest_KeepHistory.empty())
        SignManifest_KeepHistory=SignManifest_New;

    vector<string> Files=Files_New;
    Files.insert(Files.end(), Files_Signed.begin(), Files_Signed.end());
    for (size_t Pos=0; Pos<Files.size(); Pos++)
    {
        storage Current=Storage_Get(C, Files[Pos]);
        bool IsExternal=Current==Storage_ExternalOnly || (Storage==Storage_External && Current!=Storage_FileOnly);
        Stage(C, Files[Pos], Pos<Files_New.size()?SignManifest_New:SignManifest_KeepHistory, IsExternal);
    }

    return (int)Count;
}

//---------------------------------------------------------------------------
//Origin of the content which is not a digital source type: another file
static const char* const Origin_Parent="parent";

//---------------------------------------------------------------------------
//Assertion with one action declared by the user
static QJsonObject Create_Action (const QString &Name, const QString &SourceType, const QString &Description)
{
    QJsonObject Action;
    Action["action"]=Name;
    if (!SourceType.isEmpty())
        Action["digitalSourceType"]="http://cv.iptc.org/newscodes/digitalsourcetype/"+SourceType;
    if (!Description.trimmed().isEmpty())
        Action["description"]=Description.trimmed();
    QJsonObject Data;
    Data["actions"]=QJsonArray()<<Action;
    Data["allActionsIncluded"]=false;
    QJsonObject Assertion;
    Assertion["label"]="c2pa.actions.v2";
    Assertion["data"]=Data;
    return Assertion;
}

//---------------------------------------------------------------------------
bool GUI_Main_xxxx_C2PADialog::Create_Form (QWidget* parent, const QString* DefaultTitle, size_t Count, size_t Count_Signed, bool HasTimeStamp, storage &Storage, string &SignManifest_New, string &SignManifest_KeepHistory, string* SignParent)
{
    //Digital source types (IPTC NewsCodes) relevant for audio
    static const struct
    {
        const char* Code;
        const char* Text;
    }
    SourceTypes[]=
    {
        {"digitalCapture",                       QT_TR_NOOP("Digital recording of a real-life source")},
        {"humanEdits",                           QT_TR_NOOP("Edited by a human, without generative AI")},
        {"digitalCreation",                      QT_TR_NOOP("Created by a human with digital tools")},
        {"composite",                            QT_TR_NOOP("Mix of several elements")},
        {"algorithmicMedia",                     QT_TR_NOOP("Generated by an algorithm, without AI training data")},
        {"compositeWithTrainedAlgorithmicMedia", QT_TR_NOOP("Edited with generative AI")},
        {"trainedAlgorithmicMedia",              QT_TR_NOOP("Created with generative AI")},
    };

    //Actions which may be declared by the user, with their digital source type if the sound is modified
    static const struct
    {
        const char* Name;
        const char* SourceType;
        const char* Text;
    }
    Actions[]=
    {
        {"c2pa.edited.metadata", "",                                     QT_TR_NOOP("Metadata edited")},
        {"c2pa.edited",          "humanEdits",                           QT_TR_NOOP("Edited by a human, without generative AI")},
        {"c2pa.trimmed",         "humanEdits",                           QT_TR_NOOP("Trimmed at the start or at the end")},
        {"c2pa.mastered",        "humanEdits",                           QT_TR_NOOP("Mastered by a human")},
        {"c2pa.enhanced",        "algorithmicallyEnhanced",              QT_TR_NOOP("Enhanced by an algorithm, without generative AI (e.g. noise reduction)")},
        {"c2pa.edited",          "compositeWithTrainedAlgorithmicMedia", QT_TR_NOOP("Edited with generative AI")},
        {"c2pa.transcoded",      "",                                     QT_TR_NOOP("Transcoded (e.g. sampling rate changed)")},
        {"c2pa.repackaged",      "",                                     QT_TR_NOOP("File format changed, same sound")},
        {"c2pa.published",       "",                                     QT_TR_NOOP("Published")},
    };

    QDialog Form(parent);
    Form.setWindowFlags(Form.windowFlags()&(~Qt::WindowContextHelpButtonHint));
    Form.setWindowTitle(DefaultTitle?tr("Create C2PA signing manifest"):tr("Sign all open files"));

    //With several files, the title of each manifest is the file name
    QLineEdit* Title=DefaultTitle?new QLineEdit(*DefaultTitle):NULL;
    QLineEdit* Description=new QLineEdit();
    Description->setPlaceholderText(tr("Optional"));

    //By default the origin of the content is not stated: this is a signed statement, the user must make it
    QComboBox* SourceType=new QComboBox();
    SourceType->addItem(QString(), QString());
    for (size_t Pos=0; Pos<sizeof(SourceTypes)/sizeof(*SourceTypes); Pos++)
        SourceType->addItem(tr(SourceTypes[Pos].Text), QString::fromLatin1(SourceTypes[Pos].Code));

    //Or the origin is another file, with its own history
    QLineEdit* Parent=new QLineEdit();
    Parent->setReadOnly(true);
    QPushButton* Parent_Browse=new QPushButton(tr("Browse..."));
    connect(Parent_Browse, &QPushButton::clicked, &Form, [&Form, Parent](bool)
    {
        QString Name=QFileDialog::getOpenFileName(&Form, tr("Source file"), QString(), "Wave files (*.wav);;All files (*.*)");
        if (!Name.isEmpty())
            Parent->setText(Name);
    });
    QWidget* Parent_Row=new QWidget();
    QHBoxLayout* Parent_Layout=new QHBoxLayout(Parent_Row);
    Parent_Layout->setContentsMargins(0, 0, 0, 0);
    Parent_Layout->addWidget(Parent);
    Parent_Layout->addWidget(Parent_Browse);
    QLabel* Parent_Label=new QLabel(tr("Source file:"));
    if (SignParent)
        SourceType->addItem(tr("Made from another file (e.g. access copy of a preservation master)"), QString::fromLatin1(Origin_Parent));

    QComboBox* Action=new QComboBox();
    Action->addItem(tr("None"));
    for (size_t Pos=0; Pos<sizeof(Actions)/sizeof(*Actions); Pos++)
        Action->addItem(tr(Actions[Pos].Text));
    Action->setToolTip(tr("Action done outside of %1, stored in the history as declared by you and not as verified by the signer").arg("BWF MetaEdit"));

    QCheckBox* KeepHistory=NULL;
    if (Count_Signed)
    {
        KeepHistory=new QCheckBox(DefaultTitle?tr("Keep the existing manifest as the history of the file"):tr("Keep the existing manifests as the history of the files (%1 of %2)").arg(Count_Signed).arg(Count));
        KeepHistory->setChecked(true);
    }

    QCheckBox* External=new QCheckBox(tr("Store the manifest in a separate file (.c2pa)"));
    External->setChecked(Storage==Storage_External || Storage==Storage_ExternalOnly);
    External->setEnabled(Storage==Storage_File || Storage==Storage_External);
    External->setToolTip(tr("The separate file has the same name as the audio file, which is written only if its metadata is modified. It is always used for RF64, BW64 and read only files, and never used for files which already contain a manifest."));

    QDialogButtonBox* Buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    QPushButton* Ok=Buttons->button(QDialogButtonBox::Ok);

    QLabel* Warning=new QLabel(tr("The history from the existing C2PA manifest will be lost."));
    Warning->setWordWrap(true);
    Warning->setStyleSheet("color: "+GUI_Colors::Warning()+"; font-weight: bold;");

    auto Update=[=]()
    {
        //The origin is not used if the history of all files is kept, because it is already in the history,
        //and it is required if the history is not kept, because it replaces the history
        bool IsRequired=KeepHistory && !KeepHistory->isChecked();
        bool IsUsed=Count_Signed<Count || IsRequired;
        SourceType->setItemText(0, IsRequired?tr("Select..."):IsUsed?tr("Existing file, not stated"):tr("As stated in the existing manifest"));
        SourceType->setEnabled(IsUsed);
        bool IsParent=IsUsed && SourceType->currentData().toString()==QLatin1String(Origin_Parent);
        Parent_Label->setVisible(IsParent);
        Parent_Row->setVisible(IsParent);
        Action->setItemText(0, IsParent?tr("Select..."):tr("None")); //What was done from the source file is required
        Description->setEnabled((IsUsed && SourceType->currentIndex()>0 && !IsParent) || Action->currentIndex()>0);
        Warning->setVisible(IsRequired);
        Ok->setEnabled((!IsRequired || SourceType->currentIndex()>0) && (!IsParent || (!Parent->text().isEmpty() && Action->currentIndex()>0)));
    };
    connect(SourceType, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), &Form, [Update](int) {Update();});
    connect(Action, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), &Form, [Update](int) {Update();});
    connect(Parent, &QLineEdit::textChanged, &Form, [Update](const QString&) {Update();});
    if (KeepHistory)
        connect(KeepHistory, &QCheckBox::toggled, &Form, [Update](bool) {Update();});
    connect(Buttons, SIGNAL(accepted()), &Form, SLOT(accept()));
    connect(Buttons, SIGNAL(rejected()), &Form, SLOT(reject()));

    QFormLayout* Fields=new QFormLayout();
    if (Title)
        Fields->addRow(tr("Title:"), Title);
    Fields->addRow(tr("Origin of the content:"), SourceType);
    Fields->addRow(Parent_Label, Parent_Row);
    Fields->addRow(tr("Declared action:"), Action);
    Fields->addRow(tr("Description:"), Description);

    QVBoxLayout* L=new QVBoxLayout(&Form);
    if (!DefaultTitle)
    {
        QLabel* Info=new QLabel(tr("%1 file(s) will be signed at the next save. The declared action and the description are the same for all files, and the origin is the same for all files without history.").arg(Count));
        Info->setWordWrap(true);
        L->addWidget(Info);
    }
    L->addLayout(Fields);
    if (KeepHistory)
        L->addWidget(KeepHistory);
    L->addWidget(External);
    if (!HasTimeStamp)
    {
        QLabel* TimeStamp=new QLabel(tr("There is no timestamp authority in the preferences: the signature will not be valid after the end of the certificate."));
        TimeStamp->setWordWrap(true);
        L->addWidget(TimeStamp);
    }
    L->addWidget(Warning);
    L->addWidget(Buttons);
    Update();

    if (Form.exec()!=QDialog::Accepted)
        return false;
    if (External->isEnabled())
        Storage=External->isChecked()?Storage_External:Storage_File;

    QJsonObject SignManifest;
    if (Title && !Title->text().trimmed().isEmpty())
        SignManifest["title"]=Title->text().trimmed();
    QJsonArray Assertions;
    if (Action->currentIndex()>0)
    {
        size_t Pos=Action->currentIndex()-1;
        Assertions<<Create_Action(Actions[Pos].Name, Actions[Pos].SourceType, Description->text());
        SignManifest["assertions"]=Assertions;
    }
    if (KeepHistory && KeepHistory->isChecked())
        SignManifest_KeepHistory=QJsonDocument(SignManifest).toJson(QJsonDocument::Compact).toStdString();

    if (SourceType->currentData().toString()==QLatin1String(Origin_Parent))
    {
        if (SignParent)
            *SignParent=Parent->text().toUtf8().data();
    }
    else if (SourceType->currentIndex()>0)
    {
        //If there is also a declared action, the description is about this action
        Assertions.prepend(Create_Action("c2pa.created", SourceType->currentData().toString(), Assertions.isEmpty()?Description->text():QString()));
        SignManifest["assertions"]=Assertions;
    }
    SignManifest_New=QJsonDocument(SignManifest).toJson(QJsonDocument::Compact).toStdString();

    return true;
}

//---------------------------------------------------------------------------
void GUI_Main_xxxx_C2PADialog::OnMenu_ClearImport ()
{
    Stage(C, FileName, string(), false);
    SignManifestPath.clear();
    Update_PendingBanner();
}

//***************************************************************************
// Helpers
//***************************************************************************

//---------------------------------------------------------------------------
QLabel* GUI_Main_xxxx_C2PADialog::Build_StatusBanner ()
{
    //Issue with an identity, e.g. "identity not trusted" or "identity of a previous manifest not valid"
    const size_t Identity_Pos=Status.find("identity ");
    const QString Identity=Identity_Pos==string::npos?QString():QString::fromUtf8(Status.substr(Identity_Pos, Status.find(')', Identity_Pos)-Identity_Pos).c_str());
    const bool Identity_IsInvalid=Identity.endsWith("not valid");
    QString Text;
    QString Color;
    if (Status=="No")
    {
        Text=tr("No C2PA manifest found in this file.");
        Color=GUI_Colors::Neutral();
    }
    else if (Manifest.empty())
    {
        //The chunk is present but its content could not be extracted (eg the C2PA library is missing or failed)
        Text=QString(QChar(0x26A0))+" "+tr("A C2PA manifest is present, but it could not be read.");
        Color=GUI_Colors::Warning();
    }
    else if (Status.compare(0, 7, "Trusted")==0)
    {
        Text=QString(QChar(Identity.isEmpty()?0x2714:0x26A0))+" "+tr("Signature is valid and the signer is trusted");
        Color=Identity.isEmpty()?GUI_Colors::Success():(Identity_IsInvalid?GUI_Colors::Error():GUI_Colors::Warning());
    }
    else if (Status.compare(0, 5, "Valid")==0)
    {
        Text=QString(QChar(0x26A0))+" "+(Status.find("signer of a previous manifest")==string::npos?tr("Signature is valid, but the signer is not in the trust list"):tr("Signature is valid, but the signer of a previous manifest is not in the trust list"));
        Color=Identity_IsInvalid?GUI_Colors::Error():GUI_Colors::Warning();
    }
    else if (Status.compare(0, 7, "Invalid")==0)
    {
        Text=QString(QChar(0x2716))+" "+tr("Signature is invalid");
        Color=GUI_Colors::Error();
    }
    else
    {
        Text=QString(QChar(0x2139))+" "+tr("C2PA manifest present (not verified)");
        Color=GUI_Colors::Info();
    }
    if (!Identity.isEmpty())
        Text+=" ("+Identity+")";

    QLabel* Banner=new QLabel(Text);
    Banner->setWordWrap(true);
    Banner->setStyleSheet("font-size: 13pt; font-weight: bold; color: "+Color+";");

    return Banner;
}

//---------------------------------------------------------------------------
QLabel* GUI_Main_xxxx_C2PADialog::Build_ValidationItem (json_value_s* Item, const QString &Color, const QString &Glyph)
{
    QString Code=Json_String(Json_Object_Find(Item, "code"));
    QString Explanation=Json_String(Json_Object_Find(Item, "explanation"));
    QString Url=Json_String(Json_Object_Find(Item, "url"));

    QString Text="<span style='color:"+Color+";'>"+Glyph+"</span> <b>"+Code.toHtmlEscaped()+"</b>";
    if (!Explanation.isEmpty())
        Text+=" &mdash; "+Explanation.toHtmlEscaped();

    QLabel* Label=new QLabel();
    Label->setTextFormat(Qt::RichText);
    Label->setWordWrap(true);
    Label->setText(Text);
    if (!Url.isEmpty())
        Label->setToolTip(QString("<qt>%1</qt>").arg(Url.toHtmlEscaped()));

    return Label;
}

//---------------------------------------------------------------------------
QWidget* GUI_Main_xxxx_C2PADialog::Build_ValidationResults (json_value_s* ValidationResults)
{
    QList<json_value_s*> Success=Json_Members(Json_Object_Find(ValidationResults, "success"));
    QList<json_value_s*> Informational=Json_Members(Json_Object_Find(ValidationResults, "informational"));
    QList<json_value_s*> Failure=Json_Members(Json_Object_Find(ValidationResults, "failure"));

    QGroupBox* Group=new QGroupBox(tr("Validation results"));
    QVBoxLayout* Layout=new QVBoxLayout(Group);

    QLabel* Summary=new QLabel(tr("%1 check(s) passed, %2 warning(s), %3 failure(s)").arg(Success.count()).arg(Informational.count()).arg(Failure.count()));
    Summary->setStyleSheet("color: "+(Failure.isEmpty()?GUI_Colors::Success():GUI_Colors::Error())+"; font-weight: bold;");
    Layout->addWidget(Summary);

    for (int Pos=0; Pos<Failure.count(); Pos++)
        Layout->addWidget(Build_ValidationItem(Failure[Pos], GUI_Colors::Error(), QString(QChar(0x2717))));

    for (int Pos=0; Pos<Informational.count(); Pos++)
        Layout->addWidget(Build_ValidationItem(Informational[Pos], GUI_Colors::Warning(), QString(QChar(0x2139))));

    QString SpecVersion=Json_String(Json_Object_Find(ValidationResults, "specVersion"));
    QString ValidationTime=Json_String(Json_Object_Find(ValidationResults, "validationTime"));
    if (!SpecVersion.isEmpty() || !ValidationTime.isEmpty())
    {
        QLabel* Footer=Value_Label(tr("C2PA spec %1, validated %2").arg(SpecVersion, ValidationTime));
        Footer->setStyleSheet("color: "+GUI_Colors::Neutral()+";");
        Layout->addWidget(Footer);
    }

    return Group;
}

//---------------------------------------------------------------------------
QWidget* GUI_Main_xxxx_C2PADialog::Build_Manifest (json_value_s* ManifestValue, const vector<vector<string> > &History)
{
    //The history has only the manifests which are used, with one item per action
    const vector<string>* HistoryItem=NULL;
    QString Label=Json_String(Json_Object_Find(ManifestValue, "label"));
    QStringList Actions;
    for (size_t Pos=0; Pos<History.size(); Pos++)
        if (History_Value(History[Pos], "ManifestID")==Label)
        {
            HistoryItem=&History[Pos];
            Actions<<History_Value(History[Pos], "Action");
        }
    if (!HistoryItem)
        return NULL;

    QString Count=History_Value(History.back(), "Manifest");
    QGroupBox* Group=new QGroupBox(Count=="1"?tr("Manifest"):tr("Manifest %1 of %2").arg(History_Value(*HistoryItem, "Manifest"), Count));
    QVBoxLayout* Layout=new QVBoxLayout(Group);

    json_value_s* Claim=Json_Object_Find(ManifestValue, "claim.v2");
    if (!Claim)
        Claim=Json_Object_Find(ManifestValue, "claim"); //Version 1

    QFormLayout* Form=new QFormLayout();

    QString ManifestStatus=History_Value(*HistoryItem, "Status");
    QLabel* StatusWidget=Value_Label(ManifestStatus);
    StatusWidget->setStyleSheet("color: "+(ManifestStatus=="Trusted"?GUI_Colors::Success():(ManifestStatus.startsWith("Invalid")?GUI_Colors::Error():GUI_Colors::Warning()))+";");
    Form->addRow(tr("Status:"), StatusWidget);

    QString Title=Json_String(Json_Object_Find(Claim, "dc:title"));
    if (!Title.isEmpty())
        Form->addRow(tr("Title:"), Value_Label(Title));

    if (!Label.isEmpty())
        Form->addRow(tr("Manifest ID:"), Value_Label(Label));

    QString InstanceID=Json_String(Json_Object_Find(Claim, "instanceID"));
    if (!InstanceID.isEmpty())
        Form->addRow(tr("Instance ID:"), Value_Label(InstanceID));

    json_value_s* GeneratorInfo=Json_Object_Find(Claim, "claim_generator_info");
    if (GeneratorInfo && GeneratorInfo->type==json_type_array) //Version 1
        GeneratorInfo=Json_Members(GeneratorInfo).value(0);
    QString Generator=(Json_String(Json_Object_Find(GeneratorInfo, "name"))+" "+Json_String(Json_Object_Find(GeneratorInfo, "version"))).trimmed();
    if (!Generator.isEmpty())
        Form->addRow(tr("Claim generator:"), Value_Label(Generator));

    if (!Actions[0].isEmpty())
        Form->addRow(tr("Actions:"), Value_Label(Actions.join(", ")));

    json_value_s* Signature=Json_Object_Find(ManifestValue, "signature");
    QString Algorithm=Json_String(Json_Object_Find(Signature, "algorithm"));
    if (!Algorithm.isEmpty())
        Form->addRow(tr("Signature algorithm:"), Value_Label(Algorithm.toUpper()));

    json_value_s* CertificateInfo=Json_Object_Find(Signature, "certificateInfo");
    QString Subject=Json_CommonName(Json_Object_Find(CertificateInfo, "subject"));
    if (!Subject.isEmpty())
        Form->addRow(tr("Signed by:"), Value_Label(Subject));

    QString Issuer=Json_CommonName(Json_Object_Find(CertificateInfo, "issuer"));
    if (!Issuer.isEmpty())
        Form->addRow(tr("Issued by:"), Value_Label(Issuer));

    json_value_s* Validity=Json_Object_Find(CertificateInfo, "validity");
    QString NotBefore=Json_String(Json_Object_Find(Validity, "notBefore"));
    QString NotAfter=Json_String(Json_Object_Find(Validity, "notAfter"));
    if (!NotBefore.isEmpty() || !NotAfter.isEmpty())
        Form->addRow(tr("Certificate validity:"), Value_Label(NotBefore+" - "+NotAfter));

    QString Identity=History_Value(*HistoryItem, "Identity");
    if (!Identity.isEmpty())
        Form->addRow(tr("Identity:"), Value_Label(Identity));

    Layout->addLayout(Form);

    json_value_s* ValidationResults=Json_Object_Find(ManifestValue, "validationResults");
    if (ValidationResults)
        Layout->addWidget(Build_ValidationResults(ValidationResults));

    return Group;
}

//---------------------------------------------------------------------------
void GUI_Main_xxxx_C2PADialog::Update_PendingBanner ()
{
    bool HasStagedManifest=!C->Get(FileName, "C2PASignManifest").empty();
    ClearImport->setEnabled(HasStagedManifest);

    if (!HasStagedManifest)
    {
        PendingBanner->hide();
        return;
    }

    bool IsExternal=!C->Get(FileName, "C2PASignSidecar").empty();
    QString Text=IsExternal?tr("A signing manifest is staged and will be applied when this file is saved, the signed manifest will be in a separate file"):tr("A signing manifest is staged and will be applied when this file is saved");
    string SignParent=C->Get(FileName, "C2PASignParent");
    if (!SignParent.empty())
        Text+=tr(", made from %1").arg(QFileInfo(QString::fromUtf8(SignParent.c_str())).fileName());
    if (!SignManifestPath.empty())
        Text+=": "+QFileInfo(QString::fromUtf8(SignManifestPath.c_str())).fileName();
    PendingBanner->setText(QString(QChar(0x270D))+" "+Text);
    PendingBanner->show();
}

//---------------------------------------------------------------------------
QWidget* GUI_Main_xxxx_C2PADialog::Build_Summary ()
{
    QWidget* Widget=new QWidget();
    QVBoxLayout* Layout=new QVBoxLayout(Widget);
    Layout->setAlignment(Qt::AlignTop);

    Layout->addWidget(Build_StatusBanner());
    if ((Status.compare(0, 7, "Invalid")==0 || Status.find("identity ")!=string::npos) && !C->IsValid(FileName, "C2PA", Status))
    {
        QLabel* Reason=Value_Label(QString::fromUtf8(C->IsValid_LastError(FileName).c_str()));
        Reason->setWordWrap(true);
        Layout->addWidget(Reason);
    }
    if (!ExternalName.empty())
    {
        Layout->addWidget(Value_Label(tr("The manifest is in a separate file: %1").arg(QFileInfo(QString::fromUtf8(ExternalName.c_str())).fileName())));
    }

    PendingBanner=new QLabel();
    PendingBanner->setWordWrap(true);
    PendingBanner->setStyleSheet("color: "+GUI_Colors::Notice()+"; font-weight: bold;");
    PendingBanner->hide();
    Layout->addWidget(PendingBanner);

    if (Manifest.empty())
    {
        if (Status!="No")
        {
            QLabel* Hint=new QLabel(tr("The manifest may be damaged, or the file format may not be supported by the C2PA library (RF64 and BW64 files are supported only with an external manifest)."));
            Hint->setWordWrap(true);
            Hint->setStyleSheet("color: "+GUI_Colors::Neutral()+";");
            Layout->addWidget(Hint);
        }
        return Widget;
    }

    json_value_s* Root=json_parse(Manifest.data(), Manifest.size());
    if (!Root)
    {
        Layout->addWidget(new QLabel(tr("The C2PA manifest could not be parsed.")));
        return Widget;
    }

    const vector<vector<string> > History=C2PA_History(Manifest, Status);
    QList<json_value_s*> Manifests=Json_Members(Json_Object_Find(Root, "manifests"));
    int Ignored=0;
    for (int Pos=0; Pos<Manifests.count(); Pos++)
    {
        QWidget* ManifestWidget=Build_Manifest(Manifests[Pos], History);
        if (ManifestWidget)
            Layout->addWidget(ManifestWidget);
        else
            Ignored++;
    }
    if (Ignored)
        Layout->addWidget(new QLabel(tr("%1 manifest(s) ignored, not used by the active manifest.").arg(Ignored)));

    json_value_s* Generator=Json_Object_Find(Root, "jsonGenerator");
    QString GeneratorText=(Json_String(Json_Object_Find(Generator, "name"))+" "+Json_String(Json_Object_Find(Generator, "version"))).trimmed();
    if (!GeneratorText.isEmpty())
    {
        QLabel* Footer=Value_Label(tr("Generated by %1").arg(GeneratorText));
        Footer->setStyleSheet("color: "+GUI_Colors::Neutral()+"; font-style: italic;");
        Layout->addWidget(Footer);
    }

    free(Root);

    return Widget;
}

//---------------------------------------------------------------------------
QTableWidget* GUI_Main_xxxx_C2PADialog::Build_History ()
{
    static const int Width_Max=400;
    vector<string> Names=C2PA_History_Names();
    vector<vector<string> > History=C2PA_History(Manifest, Status);

    QTableWidget* Table=new QTableWidget((int)History.size(), (int)Names.size(), this);
    Table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    Table->verticalHeader()->hide();
    for (int Column=0; Column<Table->columnCount(); Column++)
    {
        QString Name=QString::fromUtf8(Names[Column].c_str());
        Name.replace(QRegularExpression("([a-z])([A-Z])"), "\\1 \\2");
        Table->setHorizontalHeaderItem(Column, new QTableWidgetItem(Name));

        bool IsEmpty=true;
        for (int Row=0; Row<Table->rowCount(); Row++)
        {
            QTableWidgetItem* Item=new QTableWidgetItem(QString::fromUtf8(History[Row][Column].c_str()));
            Item->setTextAlignment(Qt::AlignLeft|Qt::AlignTop);
            Table->setItem(Row, Column, Item);
            if (!Item->text().isEmpty())
                IsEmpty=false;
        }
        Table->setColumnHidden(Column, IsEmpty);
    }

    //Long texts are on several lines
    Table->resizeColumnsToContents();
    for (int Column=0; Column<Table->columnCount(); Column++)
        if (Table->columnWidth(Column)>Width_Max)
            Table->setColumnWidth(Column, Width_Max);
    Table->resizeRowsToContents();

    return Table;
}
