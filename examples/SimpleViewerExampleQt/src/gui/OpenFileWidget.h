/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2017 Fabian Gerold

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#pragma once

#include <QElapsedTimer>
#include <QSettings>
#include <QStringList>
#include <QWidget>
#include <ifcpp/model/StatusCallback.h>

class IfcPlusPlusSystem;
class ModelLoader;
class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;

//\brief Class OpenFileWidget: selects and loads IFC files, also from the list of recent files. It is shown over the 3D view
class OpenFileWidget : public QWidget
{
	Q_OBJECT

public:
	explicit OpenFileWidget( IfcPlusPlusSystem* system, QWidget* parent = nullptr );

	/*\brief Starts to load the files, one after the other. Does nothing if other files are being loaded at the moment
	  \param[in] append If false, the current models are removed first
	*/
	void loadIfcFiles( const QStringList& paths, bool append );
	bool isLoading() const { return m_loader != nullptr; }

	//\brief The name of the file that is loaded, its progress, and a button to cancel. It is shown over the 3D view, see signalLoading
	QWidget* getProgressWidget() { return m_progress_widget; }

signals:
	//\brief true when the first of the files starts to load, false when the last one is finished
	void signalLoading( bool is_loading );

	void signalProgressValue( double progress );		// 0...1

	//\param[in] is_appended There were other models before the files have been loaded
	void signalFileLoaded( bool is_appended );

	//\brief Messages of loading, for the log
	void signalMessage( StatusCallback::MessageType type, const QString& text );

private:
	void slotChooseFile();
	void slotLoadingFinished();
	void loadRecentFile( bool append );
	void loadNextFile();
	void updateButtons();
	void setRecentFiles( const QStringList& files );

	IfcPlusPlusSystem*	m_system;
	QSettings			m_settings;
	QStringList			m_recent_files;
	QComboBox*			m_combo_recent_files;
	QPushButton*		m_button_choose_file;
	QPushButton*		m_button_load;
	QPushButton*		m_button_append;
	QPushButton*		m_button_cancel;
	QWidget*			m_progress_widget;
	QLabel*				m_label_progress;
	QProgressBar*		m_progress_bar;

	ModelLoader*		m_loader = nullptr;		// null if no file is loaded at the moment
	QElapsedTimer		m_loading_time;			// of the current file
	QElapsedTimer		m_total_time;			// of all files of loadIfcFiles
	QStringList			m_waiting_files;		// are loaded after the current file
	int					m_num_files = 0;		// of loadIfcFiles
	bool				m_is_appending = false;	// the files are added to the models that were loaded before
	int					m_num_loaded = 0;
	int					m_num_failed = 0;
	int					m_num_canceled = 0;
};
