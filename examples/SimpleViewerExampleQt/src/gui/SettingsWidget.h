/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2024 Fabian Gerold

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#pragma once

#include <functional>
#include <QSettings>
#include <QWidget>

class IfcPlusPlusSystem;
class QCheckBox;

//\brief Class SettingsWidget: settings of the application, of the 3D view, and for the next model that is loaded. They are saved for the next start
class SettingsWidget : public QWidget
{
	Q_OBJECT

public:
	explicit SettingsWidget( IfcPlusPlusSystem* system, QWidget* parent = nullptr );

	//\brief Hide the widget for the file selection after a file has been loaded
	bool isAutoHideFileWidget() const;

protected:
	void paintEvent( QPaintEvent* event ) override;

private:
	QCheckBox* createCheckBox( const QString& text, const QString& settings_key, bool default_value, const std::function<void( bool )>& apply );

	QSettings	m_settings;
	QCheckBox*	m_check_auto_hide;
};
