#include "DataBaseAccess.h"
#include <iostream>
#include <string>
#include <io.h>
#include "ItemNotFoundException.h"


using namespace std;

sqlite3* db;

bool DataBaseAccess::open()
{
	string dbFileName = "MyDB.sqlite";

	int file_exist = _access(dbFileName.c_str(), 0);
	int res = sqlite3_open(dbFileName.c_str(), &db);

	if (res != SQLITE_OK) {
		db = nullptr;
		cout << "Failed to open DB" << endl;
		return false;
	}

	sqlite3_exec(db, "PRAGMA foreign_keys = ON;", nullptr, nullptr, nullptr);

	if (file_exist != 0) {
		const char* sqlStatement =
			"CREATE TABLE USERS (ID INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL, NAME TEXT NOT NULL);"
			"CREATE TABLE ALBUMS(ID INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL, NAME TEXT NOT NULL, USER_ID INTEGER NOT NULL, CREATION_DATE TEXT NOT NULL, FOREIGN KEY(USER_ID) REFERENCES USERS(ID));"
			"CREATE TABLE PICTURES(ID INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL, NAME TEXT NOT NULL, LOCATION TEXT NOT NULL, CREATION_DATE TEXT NOT NULL, ALBUM_ID INTEGER NOT NULL, FOREIGN KEY(ALBUM_ID) REFERENCES ALBUMS(ID));"
			"CREATE TABLE TAGS(PICTURE_ID INTEGER NOT NULL, USER_ID INTEGER NOT NULL, PRIMARY KEY(PICTURE_ID, USER_ID), FOREIGN KEY(PICTURE_ID) REFERENCES PICTURES(ID), FOREIGN KEY(USER_ID) REFERENCES USERS(ID));";

		char* errMessage = nullptr;
		res = sqlite3_exec(db, sqlStatement, nullptr, nullptr, &errMessage);
		if (res != SQLITE_OK) {
			sqlite3_free(errMessage);
			return false;
		}
	}
	return true;
}

void DataBaseAccess::close()
{
	sqlite3_close(db);
	db = nullptr;
}

void DataBaseAccess::clear()
{
	const char* tables[] = { "TAGS", "PICTURES", "ALBUMS", "USERS" };
	for (const char* table : tables) {
		string sql = "DELETE FROM " + string(table) + ";";
		sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr);
	}
}

int countCB(void* data, int argc, char** argv, char** azColName) {
	if (argc > 0 && argv[0]) {
		*(int*)data = stoi(argv[0]);
	}
	return 0;
}

int DataBaseAccess::countAlbumsOwnedOfUser(const User& user)
{
	int count = 0;
	string sqlStatement = "SELECT COUNT(*) FROM ALBUMS WHERE USER_ID = " + to_string(user.getId()) + ";";
	sqlite3_exec(db, sqlStatement.c_str(), countCB, &count, nullptr);
	return count;
}

int DataBaseAccess::countTagsOfUser(const User& user)
{
	int count = 0;
	string sqlStatement = "SELECT COUNT(*) FROM TAGS WHERE USER_ID = " + to_string(user.getId()) + ";";
	sqlite3_exec(db, sqlStatement.c_str(), countCB, &count, nullptr);
	return count;
}

int userCB(void* data, int argc, char** argv, char** azColName)
{
	auto* users = static_cast<std::list<User>*>(data);
	if (argv[0] && argv[1]) {
		users->emplace_back(stoi(argv[0]), argv[1]);
	}
	return 0;
}

User DataBaseAccess::getUser(int userId)
{
	std::list<User> users;
	string sqlStatement = "SELECT * FROM USERS WHERE ID = " + to_string(userId) + ";";
	sqlite3_exec(db, sqlStatement.c_str(), userCB, &users, nullptr);

	if (users.empty()) {
		throw ItemNotFoundException("user ID: " + to_string(userId), -1);
	}
	return users.front();
}

void DataBaseAccess::createUser(User& user)
{
	string sqlStatement = "INSERT INTO USERS (NAME) VALUES ('" + user.getName() + "');";
	sqlite3_exec(db, sqlStatement.c_str(), nullptr, nullptr, nullptr);
	user.setId((int)sqlite3_last_insert_rowid(db));
}

int pictureCB(void* data, int argc, char** argv, char** azColName)
{
	auto* pics = static_cast<std::list<Picture>*>(data);
	if (argv[0] && argv[1] && argv[2] && argv[3]) {
		pics->emplace_back(stoi(argv[0]), argv[1], argv[2], argv[3]);
	}
	return 0;
}

Picture DataBaseAccess::getTopTaggedPicture()
{
	int mostTaggedId = -1;
	const char* sqlStatement = "SELECT PICTURE_ID FROM TAGS GROUP BY PICTURE_ID ORDER BY COUNT(*) DESC LIMIT 1;";

	sqlite3_exec(db, sqlStatement, countCB, &mostTaggedId, nullptr);

	if (mostTaggedId == -1) {
		throw ItemNotFoundException("Could not find any tagged photos", 0);
	}

	std::list<Picture> results;
	string fetchSql = "SELECT * FROM PICTURES WHERE ID = " + to_string(mostTaggedId) + ";";
	sqlite3_exec(db, fetchSql.c_str(), pictureCB, &results, nullptr);

	if (results.empty()) {
		throw ItemNotFoundException("Picture ID not found", mostTaggedId);
	}
	return results.front();
}

float DataBaseAccess::averageTagsPerAlbumOfUser(const User& user)
{
	int totalAlbums = countAlbumsOwnedOfUser(user);
	if (totalAlbums == 0) return 0.0f;

	int totalTags = 0;
	string sql = "SELECT COUNT(*) FROM TAGS WHERE PICTURE_ID IN (SELECT ID FROM PICTURES WHERE ALBUM_ID IN (SELECT ID FROM ALBUMS WHERE USER_ID = " + to_string(user.getId()) + "));";
	sqlite3_exec(db, sql.c_str(), countCB, &totalTags, nullptr);

	return static_cast<float>(totalTags) / totalAlbums;
}


int albumCB(void* data, int argc, char** argv, char** azColName) {
	auto* albums = static_cast<std::list<Album>*>(data);
	if (argv[0] && argv[1] && argv[2] && argv[3]) {
		// ID, Name, CreationDate, UserID
		albums->emplace_back(stoi(argv[0]), argv[1], argv[3], stoi(argv[2]));
	}
	return 0;
}

const std::list<Album> DataBaseAccess::getAlbums() {
	std::list<Album> albums;
	sqlite3_exec(db, "SELECT * FROM ALBUMS;", albumCB, &albums, nullptr);
	return albums;
}

bool DataBaseAccess::doesAlbumExists(const std::string& albumName, int userId) {
	int count = 0;
	string sql = "SELECT COUNT(*) FROM ALBUMS WHERE NAME = '" + albumName + "' AND USER_ID = " + to_string(userId) + ";";
	sqlite3_exec(db, sql.c_str(), countCB, &count, nullptr);
	return count > 0;
}

void DataBaseAccess::createAlbum(const Album& album) {
	string sql = "INSERT INTO ALBUMS (NAME, USER_ID, CREATION_DATE) VALUES ('" +
		album.getName() + "', " + to_string(album.getOwnerId()) + ", '" + album.getCreationDate() + "');";
	sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr);
}


void DataBaseAccess::tagUserInPicture(const std::string& albumName, const std::string& pictureName, int userId) {
	string sql = "INSERT INTO TAGS (PICTURE_ID, USER_ID) SELECT P.ID, " + to_string(userId) +
		" FROM PICTURES P JOIN ALBUMS A ON P.ALBUM_ID = A.ID WHERE P.NAME = '" + pictureName +
		"' AND A.NAME = '" + albumName + "';";
	sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr);
}

void DataBaseAccess::addPictureToAlbumByName(const std::string& albumName, const Picture& picture) {
	string sql = "INSERT INTO PICTURES (NAME, LOCATION, CREATION_DATE, ALBUM_ID) "
		"SELECT '" + picture.getName() + "', '" + picture.getPath() + "', '" + picture.getCreationDate() + "', ID "
		"FROM ALBUMS WHERE NAME = '" + albumName + "';";
	sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr);
}


const std::list<Album> DataBaseAccess::getAlbumsOfUser(const User& user) {
	std::list<Album> albums;
	string sql = "SELECT * FROM ALBUMS WHERE USER_ID = " + to_string(user.getId()) + ";";
	sqlite3_exec(db, sql.c_str(), albumCB, &albums, nullptr);
	return albums;
}

void DataBaseAccess::deleteAlbum(const std::string& albumName, int userId) {
	string sql = "DELETE FROM ALBUMS WHERE NAME = '" + albumName + "' AND USER_ID = " + to_string(userId) + ";";
	sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr);
}

Album DataBaseAccess::openAlbum(const std::string& albumName) {
	std::list<Album> albums;
	string sql = "SELECT * FROM ALBUMS WHERE NAME = '" + albumName + "';";
	sqlite3_exec(db, sql.c_str(), albumCB, &albums, nullptr);

	if (albums.empty()) {
		throw ItemNotFoundException("Album not found: " + albumName, -1);
	}

	Album album = albums.front();

	std::list<Picture> pics;
	string picSql = "SELECT * FROM PICTURES WHERE ALBUM_ID = " + to_string(album.getOwnerId()) + ";";
	sqlite3_exec(db, picSql.c_str(), pictureCB, &pics, nullptr);

	for (const auto& p : pics) {
		album.addPicture(p);
	}

	return album;
}

void DataBaseAccess::printAlbums() {
	auto albums = getAlbums();
	for (const auto& album : albums) {
		cout << album << endl;
	}
}


void DataBaseAccess::removePictureFromAlbumByName(const std::string& albumName, const std::string& pictureName) {
	string sql = "DELETE FROM PICTURES WHERE NAME = '" + pictureName + "' AND ALBUM_ID IN "
		"(SELECT ID FROM ALBUMS WHERE NAME = '" + albumName + "');";
	sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr);
}

void DataBaseAccess::untagUserInPicture(const std::string& albumName, const std::string& pictureName, int userId) {
	string sql = "DELETE FROM TAGS WHERE USER_ID = " + to_string(userId) + " AND PICTURE_ID IN "
		"(SELECT P.ID FROM PICTURES P JOIN ALBUMS A ON P.ALBUM_ID = A.ID "
		"WHERE P.NAME = '" + pictureName + "' AND A.NAME = '" + albumName + "');";
	sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr);
}


bool DataBaseAccess::doesUserExists(int userId) {
	int count = 0;
	string sql = "SELECT COUNT(*) FROM USERS WHERE ID = " + to_string(userId) + ";";
	sqlite3_exec(db, sql.c_str(), countCB, &count, nullptr);
	return count > 0;
}

void DataBaseAccess::deleteUser(const User& user) {
	string sql = "DELETE FROM USERS WHERE ID = " + to_string(user.getId()) + ";";
	sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr);
}

void DataBaseAccess::printUsers() {
	std::list<User> users;
	sqlite3_exec(db, "SELECT * FROM USERS;", userCB, &users, nullptr);
	for (const auto& user : users) {
		cout << user << endl;
	}
}

int DataBaseAccess::countAlbumsTaggedOfUser(const User& user) {
	int count = 0;
	string sql = "SELECT COUNT(DISTINCT ALBUM_ID) FROM PICTURES WHERE ID IN "
		"(SELECT PICTURE_ID FROM TAGS WHERE USER_ID = " + to_string(user.getId()) + ");";
	sqlite3_exec(db, sql.c_str(), countCB, &count, nullptr);
	return count;
}

void DataBaseAccess::closeAlbum(Album& pAlbum) {}

User DataBaseAccess::getTopTaggedUser()
{
	int topUserId = -1;
	const char* sql = "SELECT USER_ID FROM TAGS GROUP BY USER_ID ORDER BY COUNT(*) DESC LIMIT 1;";
	sqlite3_exec(db, sql, countCB, &topUserId, nullptr);

	if (topUserId == -1) {
		throw ItemNotFoundException("No tagged users found", 0);
	}
	return getUser(topUserId);
}

std::list<Picture> DataBaseAccess::getTaggedPicturesOfUser(const User& user)
{
	std::list<Picture> taggedPics;
	string sql = "SELECT * FROM PICTURES WHERE ID IN (SELECT PICTURE_ID FROM TAGS WHERE USER_ID = " + to_string(user.getId()) + ");";

	sqlite3_exec(db, sql.c_str(), pictureCB, &taggedPics, nullptr);

	return taggedPics;
}