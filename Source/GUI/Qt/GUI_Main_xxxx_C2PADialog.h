// BWF MetaEdit GUI - A GUI for BWF MetaEdit
//
// This code was created in 2010 for the Library of Congress and the
// other federal government agencies participating in the Federal Agencies
// Digital Guidelines Initiative and it is in the public domain.
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

//---------------------------------------------------------------------------
#ifndef GUI_Main_xxxx_C2PADialogH
#define GUI_Main_xxxx_C2PADialogH
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
class Core;
#include <QDialog>
#include <QMap>
#include <string>
class QWidget;
class QLabel;
class QTableWidget;
class QTabWidget;
class QTextEdit;
class QPushButton;
class QDialogButtonBox;
struct json_value_s;
//---------------------------------------------------------------------------

//***************************************************************************
// GUI_Main_xxxx_C2PADialog
//***************************************************************************

class GUI_Main_xxxx_C2PADialog : public QDialog
{
    Q_OBJECT

public:
    //Constructor/Destructor
    GUI_Main_xxxx_C2PADialog(Core* C, const std::string &FileName_, QWidget* parent=NULL, bool Writable=false);

    //Stages a signing manifest for all open files which can be signed, returns the count of files
    static int Create_ForAllFiles   (Core* C, QWidget* parent);

private Q_SLOTS:
    //Actions
    void OnMenu_Export              ();
    void OnMenu_Import              ();
    void OnMenu_Create              ();
    void OnMenu_ClearImport         ();

private:
    //Internal
    Core*           C;
    std::string     FileName;
    std::string     Status;
    std::string     Manifest;
    bool            Writable;
    std::string     SignManifestPath;
    std::string     ExternalName; //External manifest, empty if the manifest is in the file

    //Widgets
    QTabWidget*         Central;
    QDialogButtonBox*   Dialog;
    QPushButton*        Export;
    QPushButton*        Import;
    QPushButton*        Create;
    QPushButton*        ClearImport;
    QLabel*             PendingBanner;

    //Storage of the signed manifest
    enum storage
    {
        Storage_File,           //In the file
        Storage_FileOnly,       //In the file, not changeable because there is already a manifest in the file
        Storage_External,       //In an external file
        Storage_ExternalOnly,   //In an external file, not changeable because of the format of the file or because it is read only
        Storage_None,           //Can not be signed
    };
    static storage Storage_Get         (Core* C, const std::string &FileName);
    static void    Stage               (Core* C, const std::string &FileName, const std::string &SignManifest, bool IsExternal, const std::string &SignParent=std::string());

    //Helpers
    static bool Create_Form            (QWidget* parent, const QString* DefaultTitle, size_t Count, size_t Count_Signed, bool HasTimeStamp, storage &Storage, std::string &SignManifest_New, std::string &SignManifest_KeepHistory, std::string* SignParent=NULL);
    QWidget* Build_Summary             ();
    QTableWidget* Build_History        ();
    QLabel*  Build_StatusBanner        ();
    QWidget* Build_Manifest            (json_value_s* ManifestValue, int Index, int Count, const QMap<QString, QString> &Identities);
    QWidget* Build_ValidationResults   (json_value_s* ValidationResults);
    QLabel*  Build_ValidationItem      (json_value_s* Item, const QString &Color, const QString &Glyph);
    void     Update_PendingBanner      ();
};

#endif
